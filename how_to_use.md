Compilare
Din directorul proiectului:

gcc -Wall -Wextra -pthread procwatch.c -o procwatch
gcc demo/c_worker.c -o demo/c_worker
Rulare daemon ProcWatch
./procwatch procwatch.conf
Daemonul va citi configurația și va porni procesele marcate cu:

autostart = true
Implicit, daemonul creează Unix socket-ul:

/tmp/procwatch.sock
Config exemplu
[process]
name = python_worker
command = python3 demo/python_worker.py
autostart = true
autorestart = true
log_file = python_worker.log
mem_threshold_mb = 50

[process]
name = crash_worker
command = python3 demo/crash_worker.py
autostart = true
autorestart = true
log_file = crash_worker.log
mem_threshold_mb = 50

[process]
name = c_worker
command = demo/c_worker
autostart = false
autorestart = true
log_file = c_worker.log
mem_threshold_mb = 50
Testare manuală prin socket
Se poate testa daemonul direct printr-un client Python scurt:

python3 -c 'import socket; s=socket.socket(socket.AF_UNIX); s.connect("/tmp/procwatch.sock"); s.sendall(b"LIST\n"); print(s.recv(20000).decode())'
Alte comenzi acceptate:

LIST
START c_worker
STOP c_worker
RESTART python_worker
LOGS python_worker 20
METRICS python_worker
ALERTS
QUIT
Server MCP
Serverul MCP se află în:

mcp_server/server.py
El face legătura între un client AI compatibil MCP și daemonul ProcWatch.

Serverul MCP nu controlează procesele direct. El trimite comenzi text către Unix socket-ul daemonului:

MCP Client -> mcp_server.py -> /tmp/procwatch.sock -> procwatch daemon
Instalare dependențe MCP
pip install -r mcp_server/requirements.txt
Fișierul requirements.txt conține:

mcp
Rulare server MCP manual
python3 mcp_server/server.py
În mod normal, serverul MCP este pornit automat de clientul AI, nu manual.

Configurare MCP în Codex
În Codex, configurația MCP se adaugă în:

~/.codex/config.toml
Bloc de configurare:

[mcp_servers.procwatch]
command = "python3"
args = ["/Users/pavelprodan/Documents/diy_process_manager/mcp_server/server.py"]
enabled = true
startup_timeout_sec = 30
După modificare, Codex trebuie repornit.

Configurare MCP în Antigravity
Pentru un client MCP care folosește JSON, configurația este:

{
  "mcpServers": {
    "procwatch": {
      "command": "python3",
      "args": [
        "/Users/pavelprodan/Documents/diy_process_manager/mcp_server/server.py"
      ]
    }
  }
}
Într-o interfață grafică, valorile sunt:

Name: procwatch
Command: python3
Arguments: /Users/pavelprodan/Documents/diy_process_manager/mcp_server/server.py
Transport: stdio
Tools MCP expuse
Serverul MCP expune următoarele tools:

list_processes()
start_process(name)
stop_process(name)
restart_process(name)
get_logs(name, lines=20)
get_metrics(name)
get_alerts()
Flux demo recomandat
Compilează daemonul și procesul C de test:
gcc -Wall -Wextra -pthread procwatch.c -o procwatch
gcc demo/c_worker.c -o demo/c_worker
Pornește daemonul:
./procwatch procwatch.conf
Pornește Codex sau Antigravity cu MCP-ul configurat.

Cere AI-ului:

List ProcWatch processes.
Pornește procesul C:
Start c_worker.
Cere loguri:
Show last 20 logs for python_worker.
Oprește sau repornește un proces:
Restart python_worker.
Verifică alertele:
Show ProcWatch alerts.



Codex / Antigravity
        |
        | MCP stdio
        v
mcp_server/server.py
        |
        | Unix socket /tmp/procwatch.sock
        v
./procwatch procwatch.conf
        |
        v
procesele monitorizate