#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MAX_PROCESSES 16
#define MAX_NAME 64
#define MAX_COMMAND 256
#define MAX_PATH 256
#define MAX_LINE 512
#define MAX_ARGS 32
#define MAX_ALERTS 100
#define SOCKET_PATH "/tmp/procwatch.sock"

typedef struct {
    char name[MAX_NAME];
    char command[MAX_COMMAND];
    int autostart;
    int autorestart;
    char log_file[MAX_PATH];
    int mem_threshold_mb;

    pid_t pid;
    int running;
    int intentional_stop;
    int restart_count;
    int last_mem_mb;
    time_t start_time;
} Process;

typedef struct {
    int fd;
    char process_name[MAX_NAME];
    char log_file[MAX_PATH];
} LogThreadArgs;

typedef struct {
    time_t timestamp;
    char process_name[MAX_NAME];
    char message[256];
} Alert;

Process processes[MAX_PROCESSES];
int process_count = 0;

pthread_mutex_t process_lock = PTHREAD_MUTEX_INITIALIZER;

Alert alert_queue[MAX_ALERTS];
int alert_queue_count = 0;
Alert alert_history[MAX_ALERTS];
int alert_history_count = 0;
pthread_mutex_t alert_lock = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t alert_available = PTHREAD_COND_INITIALIZER;

volatile sig_atomic_t keep_running = 1;
int global_server_fd = -1;

/* Configurare socket */
const char *get_socket_path(void) {
    char *value;

    value = getenv("PROCWATCH_SOCKET");
    if (value != NULL && value[0] != '\0') {
        return value;
    }

    return SOCKET_PATH;
}

/* Helpere */
void split_command(char *command, char *args[]) {
    int count;
    char *token;

    count = 0;
    token = strtok(command, " ");

    while (token != NULL && count < MAX_ARGS - 1) {
        args[count] = token;
        count++;
        token = strtok(NULL, " ");
    }

    args[count] = NULL;
}

char *trim(char *text) {
    char *end;

    while (isspace((unsigned char)*text)) {
        text++;
    }

    if (*text == '\0') {
        return text;
    }

    end = text + strlen(text) - 1;
    while (end > text && isspace((unsigned char)*end)) {
        *end = '\0';
        end--;
    }

    return text;
}

int parse_bool(char *text) {
    if (strcmp(text, "true") == 0) {
        return 1;
    }

    if (strcmp(text, "1") == 0) {
        return 1;
    }

    if (strcmp(text, "yes") == 0) {
        return 1;
    }

    return 0;
}

void set_default_process_values(Process *p){
    p->autostart = 0;
    p->autorestart = 0;
    p->mem_threshold_mb = 0;
    p->pid = 0;
    p->running = 0;
    p->intentional_stop = 0;
    p->restart_count = 0;
    p->last_mem_mb = 0;
    p->start_time = 0;
}

/* Fisier config */
void finish_config_defaults(void){
    for (int i = 0; i < process_count; i++) {
        if (processes[i].log_file[0] == '\0' && processes[i].name[0] != '\0') {
            snprintf(processes[i].log_file, MAX_PATH, "%s.log", processes[i].name);
        }
    }
}

int load_config(const char *path){
    FILE *file;
    char line[MAX_LINE];
    Process *current;

    file = fopen(path, "r");
    if (file == NULL) {
        printf("Nu pot deschide config: %s\n", path);
        return -1;
    }

    current = NULL;

    while (fgets(line, sizeof(line), file) != NULL) {
        char *clean_line;
        char *equal;
        char *key;
        char *value;

        clean_line = trim(line);

        if (clean_line[0] == '\0') {
            continue;
        }

        if (clean_line[0] == '#') {
            continue;
        }

        if (strcmp(clean_line, "[process]") == 0) {
            if (process_count >= MAX_PROCESSES) {
                continue;
            }

            current = &processes[process_count];
            memset(current, 0, sizeof(Process));
            set_default_process_values(current);
            process_count++;
            continue;
        }

        if (current == NULL) {
            continue;
        }

        equal = strchr(clean_line, '=');
        if (equal == NULL) {
            continue;
        }

        *equal = '\0';
        key = trim(clean_line);
        value = trim(equal + 1);

        if (strcmp(key, "name") == 0) {
            strncpy(current->name, value, MAX_NAME - 1);
        } else if (strcmp(key, "command") == 0) {
            strncpy(current->command, value, MAX_COMMAND - 1);
        } else if (strcmp(key, "autostart") == 0) {
            current->autostart = parse_bool(value);
        } else if (strcmp(key, "autorestart") == 0) {
            current->autorestart = parse_bool(value);
        } else if (strcmp(key, "log_file") == 0 || strcmp(key, "stdout_log") == 0) {
            strncpy(current->log_file, value, MAX_PATH - 1);
        } else if (strcmp(key, "mem_threshold_mb") == 0) {
            current->mem_threshold_mb = atoi(value);
        }
    }

    fclose(file);
    finish_config_defaults();

    return 0;
}

/* Cautare */
int find_process_index_by_name(const char *name){
    for (int i = 0; i < process_count; i++) {
        if (strcmp(processes[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

int find_process_index_by_pid(pid_t pid) {
    for (int i = 0; i < process_count; i++) {
        if (processes[i].pid == pid) {
            return i;
        }
    }

    return -1;
}



void *log_capture_thread(void *data) {
    LogThreadArgs *args;
    FILE *log_file;
    char buffer[256];
    ssize_t bytes_read;

    args = (LogThreadArgs *)data;
    log_file = fopen(args->log_file, "a");

    while ((bytes_read = read(args->fd, buffer, sizeof(buffer) - 1)) > 0) {
        buffer[bytes_read] = '\0';

        if (log_file != NULL) {
            fprintf(log_file, "%s", buffer);
            fflush(log_file);
        }
    }

    if (log_file != NULL) {
        fclose(log_file);
    }

    close(args->fd);
    free(args);

    return NULL;
}

/* Lifecycle procese */
int start_process_index(int index){
    int pipe_fd[2];
    pid_t pid;
    pthread_t thread_id;
    LogThreadArgs *log_args;

    pthread_mutex_lock(&process_lock);

    if (index < 0 || index >= process_count) {
        pthread_mutex_unlock(&process_lock);
        return -1;
    }

    if (processes[index].running) {
        pthread_mutex_unlock(&process_lock);
        return 0;
    }

    if (pipe(pipe_fd) < 0) {
        pthread_mutex_unlock(&process_lock);
        return -1;
    }

    pid = fork();

    if (pid < 0) {
        close(pipe_fd[0]);
        close(pipe_fd[1]);
        pthread_mutex_unlock(&process_lock);
        return -1;
    }

    if (pid == 0) {
        char command_copy[MAX_COMMAND];
        char *args[MAX_ARGS];

        close(pipe_fd[0]);
        dup2(pipe_fd[1], STDOUT_FILENO);
        dup2(pipe_fd[1], STDERR_FILENO);
        close(pipe_fd[1]);

        strncpy(command_copy, processes[index].command, MAX_COMMAND - 1);
        command_copy[MAX_COMMAND - 1] = '\0';
        split_command(command_copy, args);

        if (args[0] == NULL) {
            exit(1);
        }

        execvp(args[0], args);
        exit(1);
    }

    close(pipe_fd[1]);

    processes[index].pid = pid;
    processes[index].running = 1;
    processes[index].intentional_stop = 0;
    processes[index].start_time = time(NULL);

    log_args = malloc(sizeof(LogThreadArgs));
    if (log_args != NULL) {
        log_args->fd = pipe_fd[0];
        strncpy(log_args->process_name, processes[index].name, MAX_NAME - 1);
        log_args->process_name[MAX_NAME - 1] = '\0';
        strncpy(log_args->log_file, processes[index].log_file, MAX_PATH - 1);
        log_args->log_file[MAX_PATH - 1] = '\0';

        pthread_create(&thread_id, NULL, log_capture_thread, log_args);
        pthread_detach(thread_id);
    } else {
        close(pipe_fd[0]);
    }

    pthread_mutex_unlock(&process_lock);

    return 0;
}

int start_process_by_name(const char *name){
    int index;

    pthread_mutex_lock(&process_lock);
    index = find_process_index_by_name(name);
    pthread_mutex_unlock(&process_lock);

    if (index < 0) {
        return -1;
    }

    return start_process_index(index);
}

void mark_process_stopped(int index){
    if (index < 0 || index >= process_count) {
        return;
    }

    processes[index].pid = 0;
    processes[index].running = 0;
    processes[index].last_mem_mb = 0;
    processes[index].start_time = 0;
}

int stop_process_index(int index) {
    pid_t pid;
    int status;
    int result;

    pthread_mutex_lock(&process_lock);

    if (index < 0 || index >= process_count) {
        pthread_mutex_unlock(&process_lock);
        return -1;
    }

    if (!processes[index].running) {
        pthread_mutex_unlock(&process_lock);
        return 0;
    }

    processes[index].intentional_stop = 1;
    pid = processes[index].pid;

    pthread_mutex_unlock(&process_lock);

    kill(pid, SIGTERM);

    for (int i = 0; i < 5; i++) {
        result = waitpid(pid, &status, WNOHANG);
        if (result == pid || result == -1) {
            pthread_mutex_lock(&process_lock);
            mark_process_stopped(index);
            pthread_mutex_unlock(&process_lock);
            return 0;
        }
        sleep(1);
    }

    kill(pid, SIGKILL);
    waitpid(pid, &status, 0);

    pthread_mutex_lock(&process_lock);
    mark_process_stopped(index);
    pthread_mutex_unlock(&process_lock);

    return 0;
}

int stop_process_by_name(const char *name) {
    int index;

    pthread_mutex_lock(&process_lock);
    index = find_process_index_by_name(name);
    pthread_mutex_unlock(&process_lock);

    if (index < 0) {
        return -1;
    }

    return stop_process_index(index);
}

int restart_process_by_name(const char *name) {
    int index;

    pthread_mutex_lock(&process_lock);
    index = find_process_index_by_name(name);
    pthread_mutex_unlock(&process_lock);

    if (index < 0) {
        return -1;
    }

    stop_process_index(index);

    pthread_mutex_lock(&process_lock);
    processes[index].restart_count++;
    pthread_mutex_unlock(&process_lock);

    return start_process_index(index);
}

/* Coada de alerte */
void push_alert(const char *process_name, const char *message) {
    Alert alert;
    int i;

    alert.timestamp = time(NULL);
    strncpy(alert.process_name, process_name, MAX_NAME - 1);
    alert.process_name[MAX_NAME - 1] = '\0';
    strncpy(alert.message, message, sizeof(alert.message) - 1);
    alert.message[sizeof(alert.message) - 1] = '\0';

    pthread_mutex_lock(&alert_lock);

    if (alert_queue_count >= MAX_ALERTS) {
        for (i = 1; i < MAX_ALERTS; i++) {
            alert_queue[i - 1] = alert_queue[i];
        }
        alert_queue_count = MAX_ALERTS - 1;
    }

    alert_queue[alert_queue_count] = alert;
    alert_queue_count++;

    pthread_cond_signal(&alert_available);
    pthread_mutex_unlock(&alert_lock);
}

void add_alert_to_history(Alert alert) {
    int i;

    if (alert_history_count >= MAX_ALERTS) {
        for (i = 1; i < MAX_ALERTS; i++) {
            alert_history[i - 1] = alert_history[i];
        }
        alert_history_count = MAX_ALERTS - 1;
    }

    alert_history[alert_history_count] = alert;
    alert_history_count++;
}

void *alert_consumer_thread(void *data) {
    Alert alert;
    int i;

    (void)data;

    while (keep_running) {
        pthread_mutex_lock(&alert_lock);

        while (alert_queue_count == 0 && keep_running) {
            pthread_cond_wait(&alert_available, &alert_lock);
        }

        if (!keep_running) {
            pthread_mutex_unlock(&alert_lock);
            break;
        }

        alert = alert_queue[0];

        for (i = 1; i < alert_queue_count; i++) {
            alert_queue[i - 1] = alert_queue[i];
        }
        alert_queue_count--;

        add_alert_to_history(alert);

        pthread_mutex_unlock(&alert_lock);

        printf("ALERTA [%s]: %s\n", alert.process_name, alert.message);
    }

    return NULL;
}

/* Procesare /proc  */
int read_memory_mb(pid_t pid) {
    char path[128];
    char line[MAX_LINE];
    FILE *file;
    int memory_kb;

    snprintf(path, sizeof(path), "/proc/%d/status", pid);

    file = fopen(path, "r");
    if (file == NULL) {
        return 0;
    }

    memory_kb = 0;

    while (fgets(line, sizeof(line), file) != NULL) {
        if (strncmp(line, "VmRSS:", 6) == 0) {
            sscanf(line, "VmRSS: %d kB", &memory_kb);
            break;
        }
    }

    fclose(file);

    return memory_kb / 1024;
}

void *monitor_thread(void *data) {
    int i;

    (void)data;

    while (keep_running) {
        pthread_mutex_lock(&process_lock);

        for (i = 0; i < process_count; i++) {
            pid_t pid;
            int mem_mb;
            int threshold;
            char name[MAX_NAME];
            char message[256];

            if (!processes[i].running) {
                continue;
            }

            pid = processes[i].pid;
            threshold = processes[i].mem_threshold_mb;
            strncpy(name, processes[i].name, MAX_NAME - 1);
            name[MAX_NAME - 1] = '\0';

            pthread_mutex_unlock(&process_lock);

            mem_mb = read_memory_mb(pid);

            pthread_mutex_lock(&process_lock);

            if (i < process_count && processes[i].pid == pid) {
                processes[i].last_mem_mb = mem_mb;
            }

            if (threshold > 0 && mem_mb > threshold) {
                snprintf(message, sizeof(message), "Memorie peste prag: %d MB > %d MB", mem_mb, threshold);
                pthread_mutex_unlock(&process_lock);
                push_alert(name, message);
                pthread_mutex_lock(&process_lock);
            }
        }

        pthread_mutex_unlock(&process_lock);
        sleep(3);
    }

    return NULL;
}

/* Detectare procese oprite si autorestart */
void *reaper_thread(void *data) {
    int status;
    pid_t pid;

    (void)data;

    while (keep_running) {
        pid = waitpid(-1, &status, WNOHANG);

        while (pid > 0) {
            int index;
            int should_restart;

            pthread_mutex_lock(&process_lock);

            index = find_process_index_by_pid(pid);
            should_restart = 0;

            if (index >= 0) {
                if (processes[index].autorestart && !processes[index].intentional_stop) {
                    should_restart = 1;
                    processes[index].restart_count++;
                }

                mark_process_stopped(index);
            }

            pthread_mutex_unlock(&process_lock);

            if (should_restart) {
                sleep(1);
                start_process_index(index);
            }

            pid = waitpid(-1, &status, WNOHANG);
        }

        sleep(1);
    }

    return NULL;
}




/* JSON pt MCP*/
void json_escape(char *dest, const char *src, int max_dest) {
    int i=0,j=0;

    while (src[i] != '\0' && j < max_dest - 1) {
        if (src[i] == '"' || src[i] == '\\') {
            if (j < max_dest - 2) {
                dest[j] = '\\';
                j++;
                dest[j] = src[i];
                j++;
            }
        } else if (src[i] == '\n') {
            if (j < max_dest - 3) {
                dest[j] = '\\';
                dest[j + 1] = 'n';
                j += 2;
            }
        } else {
            dest[j] = src[i];
            j++;
        }

        i++;
    }

    dest[j] = '\0';
}

void append_text(char *response, int response_size, const char *text){
    strncat(response, text, response_size - strlen(response) - 1);
}

void build_list_response(char *response, int response_size){
    char item[512];

    response[0] = '\0';
    append_text(response, response_size, "[");

    pthread_mutex_lock(&process_lock);

    for (int i = 0; i < process_count; i++) {
        int uptime;

        uptime = 0;
        if (processes[i].running) {
            uptime = (int)(time(NULL) - processes[i].start_time);
        }

        snprintf(item, sizeof(item),
                 "%s{\"name\":\"%s\",\"pid\":%d,\"status\":\"%s\",\"uptime\":%d,\"restarts\":%d,\"mem_mb\":%d}",
                 i == 0 ? "" : ",",
                 processes[i].name,
                 processes[i].pid,
                 processes[i].running ? "RUNNING" : "STOPPED",
                 uptime,
                 processes[i].restart_count,
                 processes[i].last_mem_mb);

        append_text(response, response_size, item);
    }

    pthread_mutex_unlock(&process_lock);

    append_text(response, response_size, "]\n");
}

void build_metrics_response(const char *name, char *response, int response_size){
    pthread_mutex_lock(&process_lock);
    int index = find_process_index_by_name(name);

    if (index < 0) {
        snprintf(response, response_size, "{\"ok\":false,\"error\":\"process not found\"}\n");
    } else {
        snprintf(response, response_size,
                 "{\"ok\":true,\"name\":\"%s\",\"pid\":%d,\"running\":%s,\"mem_mb\":%d,\"restarts\":%d}\n",
                 processes[index].name,
                 processes[index].pid,
                 processes[index].running ? "true" : "false",
                 processes[index].last_mem_mb,
                 processes[index].restart_count);
    }

    pthread_mutex_unlock(&process_lock);
}

void build_alerts_response(char *response, int response_size) {
    char item[512];
    char escaped[256];

    response[0] = '\0';
    append_text(response, response_size, "[");

    pthread_mutex_lock(&alert_lock);

    for (int i = 0; i < alert_history_count; i++) {
        json_escape(escaped, alert_history[i].message, sizeof(escaped));

        snprintf(item, sizeof(item),
                 "%s{\"time\":%ld,\"process\":\"%s\",\"message\":\"%s\"}",
                 i == 0 ? "" : ",",
                 (long)alert_history[i].timestamp,
                 alert_history[i].process_name,
                 escaped);

        append_text(response, response_size, item);
    }

    pthread_mutex_unlock(&alert_lock);

    append_text(response, response_size, "]\n");
}

void build_logs_response(const char *name, int lines_count, char *response, int response_size) {
    int index;
    FILE *file;
    char saved_lines[100][MAX_LINE];
    int saved_count;
    char line[MAX_LINE];
    char escaped[MAX_LINE * 2];
    int i;

    if (lines_count <= 0) {
        lines_count = 20;
    }

    if (lines_count > 100) {
        lines_count = 100;
    }

    pthread_mutex_lock(&process_lock);
    index = find_process_index_by_name(name);
    pthread_mutex_unlock(&process_lock);

    if (index < 0) {
        snprintf(response, response_size, "{\"ok\":false,\"error\":\"process not found\"}\n");
        return;
    }

    file = fopen(processes[index].log_file, "r");
    if (file == NULL) {
        snprintf(response, response_size, "[]\n");
        return;
    }

    saved_count = 0;

    while (fgets(line, sizeof(line), file) != NULL) {
        if (saved_count < lines_count) {
            strncpy(saved_lines[saved_count], line, MAX_LINE - 1);
            saved_lines[saved_count][MAX_LINE - 1] = '\0';
            saved_count++;
        } else {
            for (i = 1; i < lines_count; i++) {
                strncpy(saved_lines[i - 1], saved_lines[i], MAX_LINE);
            }
            strncpy(saved_lines[lines_count - 1], line, MAX_LINE - 1);
            saved_lines[lines_count - 1][MAX_LINE - 1] = '\0';
        }
    }

    fclose(file);

    response[0] = '\0';
    append_text(response, response_size, "[");

    for (i = 0; i < saved_count; i++) {
        json_escape(escaped, saved_lines[i], sizeof(escaped));
        append_text(response, response_size, i == 0 ? "\"" : ",\"");
        append_text(response, response_size, escaped);
        append_text(response, response_size, "\"");
    }

    append_text(response, response_size, "]\n");
}


/////////////////////////////////////






/* Procesare comenzi socket */
void handle_command(char *command, char *response, int response_size) {
    char *cmd;
    char *arg1;
    char *arg2;
    int result;

    command = trim(command);
    cmd = strtok(command, " \t\n");
    arg1 = strtok(NULL, " \t\n");
    arg2 = strtok(NULL, " \t\n");

    if (cmd == NULL) {
        snprintf(response, response_size, "{\"ok\":false,\"error\":\"empty command\"}\n");
        return;
    }

    if (strcmp(cmd, "LIST") == 0) {
        build_list_response(response, response_size);
    } else if (strcmp(cmd, "START") == 0 && arg1 != NULL) {
        result = start_process_by_name(arg1);
        snprintf(response, response_size, "{\"ok\":%s}\n", result == 0 ? "true" : "false");
    } else if (strcmp(cmd, "STOP") == 0 && arg1 != NULL) {
        result = stop_process_by_name(arg1);
        snprintf(response, response_size, "{\"ok\":%s}\n", result == 0 ? "true" : "false");
    } else if (strcmp(cmd, "RESTART") == 0 && arg1 != NULL) {
        result = restart_process_by_name(arg1);
        snprintf(response, response_size, "{\"ok\":%s}\n", result == 0 ? "true" : "false");
    } else if (strcmp(cmd, "LOGS") == 0 && arg1 != NULL) {
        int lines_count;

        lines_count = 20;
        if (arg2 != NULL) {
            lines_count = atoi(arg2);
        }

        build_logs_response(arg1, lines_count, response, response_size);
    } else if (strcmp(cmd, "METRICS") == 0 && arg1 != NULL) {
        build_metrics_response(arg1, response, response_size);
    } else if (strcmp(cmd, "ALERTS") == 0) {
        build_alerts_response(response, response_size);
    } else if (strcmp(cmd, "QUIT") == 0) {
        keep_running = 0;
        snprintf(response, response_size, "{\"ok\":true}\n");
    } else {
        snprintf(response, response_size, "{\"ok\":false,\"error\":\"unknown command\"}\n");
    }
}

void handle_client(int client_fd) {
    char command[1024];
    char response[16384];
    ssize_t bytes_read;

    bytes_read = read(client_fd, command, sizeof(command) - 1);

    if (bytes_read <= 0) {
        return;
    }

    command[bytes_read] = '\0';

    handle_command(command, response, sizeof(response));
    write(client_fd, response, strlen(response));
}

/* Server IPC */
void run_ipc_server(void) {
    int server_fd;
    int client_fd;
    const char *socket_path;
    struct sockaddr_un addr;

    socket_path = get_socket_path();

    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd < 0) {
        printf("Nu pot crea socket Unix: %s\n", strerror(errno));
        return;
    }
    global_server_fd = server_fd;

    unlink(socket_path);

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, socket_path, sizeof(addr.sun_path) - 1);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        printf("Nu pot face bind pe %s: %s\n", socket_path, strerror(errno));
        close(server_fd);
        return;
    }

    listen(server_fd, 5);

    printf("Socketul este salvat aici: %s\n", socket_path);

    while (keep_running) {
        client_fd = accept(server_fd, NULL, NULL);

        if (client_fd < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }

        handle_client(client_fd);
        close(client_fd);
    }

    close(server_fd);
    global_server_fd = -1;
    unlink(socket_path);
}

/* Pornire si oprire procese administrate */
void start_autostart_processes(void) {
    for (int i = 0; i < process_count; i++) {
        if (processes[i].autostart) {
            start_process_index(i);
        }
    }
}

void stop_all_processes(void){
    for (int i = 0; i < process_count; i++) {
        stop_process_index(i);
    }
}

/* Semnale si afisare stare initiala */
void handle_signal(int signal_number) {
    (void)signal_number;
    keep_running = 0;

    if (global_server_fd != -1) {
        close(global_server_fd);
        global_server_fd = -1;
    }
}

void print_loaded_processes(void) {

    printf("Procese incarcate din config: %d\n", process_count);

    for (int i = 0; i < process_count; i++) {
        printf("- %s: %s\n", processes[i].name, processes[i].command);
    }
}




int main(int argc, char *argv[]) {
    const char *config_path;
    pthread_t monitor_thread_id;
    pthread_t reaper_thread_id;
    pthread_t alert_thread_id;

    config_path = "procwatch.conf";

    if (argc >= 2) {
        config_path = argv[1];
    }

    signal(SIGINT, handle_signal);
    signal(SIGTERM, handle_signal);

    if (load_config(config_path) != 0) {
        return 1;
    }

    print_loaded_processes();

    pthread_create(&monitor_thread_id, NULL, monitor_thread, NULL);
    pthread_create(&reaper_thread_id, NULL, reaper_thread, NULL);
    pthread_create(&alert_thread_id, NULL, alert_consumer_thread, NULL);

    start_autostart_processes();
    run_ipc_server();

    stop_all_processes();

    keep_running = 0;
    pthread_cond_signal(&alert_available);

    pthread_join(monitor_thread_id, NULL);
    pthread_join(reaper_thread_id, NULL);
    pthread_join(alert_thread_id, NULL);

    return 0;
}
