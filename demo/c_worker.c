#include <stdio.h>
#include <unistd.h>

int main(void)
{
    int counter = 0;
    pid_t pid = getpid();

    while (1) {
        printf("[c_worker] pid=%d counter=%d\n", pid, counter);
        fflush(stdout);
        counter++;
        sleep(3);
    }

    return 0;
}
