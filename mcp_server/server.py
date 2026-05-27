import json
import socket
from typing import Any

from mcp.server.fastmcp import FastMCP


SOCKET_PATH = "/tmp/procwatch.sock"

mcp = FastMCP("ProcWatch")


def send_procwatch_command(command: str) -> Any:
    client = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    client.connect(SOCKET_PATH)

    client.sendall((command + "\n").encode("utf-8"))

    response_parts = []
    while True:
        chunk = client.recv(4096)
        if not chunk:
            break
        response_parts.append(chunk)

    client.close()

    response_text = b"".join(response_parts).decode("utf-8").strip()

    try:
        return json.loads(response_text)
    except json.JSONDecodeError:
        return {"raw_response": response_text}


@mcp.tool()
def list_processes() -> Any:
    """Returneaza lista proceselor supravegheate de ProcWatch."""
    return send_procwatch_command("LIST")


@mcp.tool()
def start_process(name: str) -> Any:
    """Porneste un proces dupa numele sau din configuratia ProcWatch."""
    return send_procwatch_command(f"START {name}")


@mcp.tool()
def stop_process(name: str) -> Any:
    """Opreste un proces supravegheat de ProcWatch."""
    return send_procwatch_command(f"STOP {name}")


@mcp.tool()
def restart_process(name: str) -> Any:
    """Reporneste un proces supravegheat de ProcWatch."""
    return send_procwatch_command(f"RESTART {name}")


@mcp.tool()
def get_logs(name: str, lines: int = 20) -> Any:
    """Returneaza ultimele linii de log pentru un proces."""
    return send_procwatch_command(f"LOGS {name} {lines}")


@mcp.tool()
def get_metrics(name: str) -> Any:
    """Returneaza metricile simple pentru un proces: PID, status, RAM si restarturi."""
    return send_procwatch_command(f"METRICS {name}")


@mcp.tool()
def get_alerts() -> Any:
    """Returneaza alertele generate de ProcWatch."""
    return send_procwatch_command("ALERTS")


if __name__ == "__main__":
    mcp.run()
