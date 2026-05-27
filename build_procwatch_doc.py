from docx import Document
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.enum.section import WD_SECTION
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Inches, Pt, RGBColor


OUT = "ProcWatch_documentatie_si_schita_prezentare.docx"


def set_cell_margins(cell, top=80, start=120, bottom=80, end=120):
    tc = cell._tc
    tc_pr = tc.get_or_add_tcPr()
    tc_mar = tc_pr.first_child_found_in("w:tcMar")
    if tc_mar is None:
        tc_mar = OxmlElement("w:tcMar")
        tc_pr.append(tc_mar)

    for m, v in {"top": top, "start": start, "bottom": bottom, "end": end}.items():
        node = tc_mar.find(qn(f"w:{m}"))
        if node is None:
            node = OxmlElement(f"w:{m}")
            tc_mar.append(node)
        node.set(qn("w:w"), str(v))
        node.set(qn("w:type"), "dxa")


def set_table_borders(table):
    tbl = table._tbl
    tbl_pr = tbl.tblPr
    borders = tbl_pr.first_child_found_in("w:tblBorders")
    if borders is None:
        borders = OxmlElement("w:tblBorders")
        tbl_pr.append(borders)

    for border_name in ["top", "left", "bottom", "right", "insideH", "insideV"]:
        border = borders.find(qn(f"w:{border_name}"))
        if border is None:
            border = OxmlElement(f"w:{border_name}")
            borders.append(border)
        border.set(qn("w:val"), "single")
        border.set(qn("w:sz"), "4")
        border.set(qn("w:space"), "0")
        border.set(qn("w:color"), "D9D9D9")


def shade_cell(cell, color):
    tc_pr = cell._tc.get_or_add_tcPr()
    shd = tc_pr.first_child_found_in("w:shd")
    if shd is None:
        shd = OxmlElement("w:shd")
        tc_pr.append(shd)
    shd.set(qn("w:fill"), color)


def add_heading(doc, text, level):
    p = doc.add_heading(text, level=level)
    return p


def add_body(doc, text):
    p = doc.add_paragraph(text)
    p.style = doc.styles["Normal"]
    return p


def add_bullet(doc, text):
    p = doc.add_paragraph(text, style="List Bullet")
    return p


def add_number(doc, text):
    p = doc.add_paragraph(text, style="List Number")
    return p


def add_code_block(doc, text):
    for line in text.splitlines():
        p = doc.add_paragraph()
        p.paragraph_format.space_after = Pt(0)
        run = p.add_run(line)
        run.font.name = "Courier New"
        run._element.rPr.rFonts.set(qn("w:eastAsia"), "Courier New")
        run.font.size = Pt(9.5)
    doc.add_paragraph()


def style_document(doc):
    section = doc.sections[0]
    section.top_margin = Inches(1)
    section.bottom_margin = Inches(1)
    section.left_margin = Inches(1)
    section.right_margin = Inches(1)
    section.header_distance = Inches(0.492)
    section.footer_distance = Inches(0.492)

    normal = doc.styles["Normal"]
    normal.font.name = "Calibri"
    normal.font.size = Pt(11)
    normal.paragraph_format.space_before = Pt(0)
    normal.paragraph_format.space_after = Pt(6)
    normal.paragraph_format.line_spacing = 1.10

    for style_name in ["List Bullet", "List Number"]:
        style = doc.styles[style_name]
        style.font.name = "Calibri"
        style.font.size = Pt(11)
        style.paragraph_format.space_after = Pt(8)
        style.paragraph_format.line_spacing = 1.167

    title = doc.styles["Title"]
    title.font.name = "Calibri"
    title.font.size = Pt(20)
    title.font.bold = True
    title.font.color.rgb = RGBColor(0x1F, 0x4D, 0x78)
    title.paragraph_format.space_after = Pt(8)

    h1 = doc.styles["Heading 1"]
    h1.font.name = "Calibri"
    h1.font.size = Pt(16)
    h1.font.color.rgb = RGBColor(0x2E, 0x74, 0xB5)
    h1.paragraph_format.space_before = Pt(16)
    h1.paragraph_format.space_after = Pt(8)

    h2 = doc.styles["Heading 2"]
    h2.font.name = "Calibri"
    h2.font.size = Pt(13)
    h2.font.color.rgb = RGBColor(0x2E, 0x74, 0xB5)
    h2.paragraph_format.space_before = Pt(12)
    h2.paragraph_format.space_after = Pt(6)

    h3 = doc.styles["Heading 3"]
    h3.font.name = "Calibri"
    h3.font.size = Pt(12)
    h3.font.color.rgb = RGBColor(0x1F, 0x4D, 0x78)
    h3.paragraph_format.space_before = Pt(8)
    h3.paragraph_format.space_after = Pt(4)


def add_command_table(doc):
    table = doc.add_table(rows=1, cols=3)
    table.autofit = False
    table.columns[0].width = Inches(1.4)
    table.columns[1].width = Inches(2.0)
    table.columns[2].width = Inches(3.0)
    set_table_borders(table)

    headers = ["Comanda", "Parametri", "Rol"]
    for i, header in enumerate(headers):
        cell = table.rows[0].cells[i]
        shade_cell(cell, "F2F4F7")
        set_cell_margins(cell)
        run = cell.paragraphs[0].add_run(header)
        run.bold = True

    rows = [
        ("LIST", "-", "Returneaza toate procesele si statusul lor."),
        ("START", "name", "Porneste un proces configurat, daca este oprit."),
        ("STOP", "name", "Trimite SIGTERM si apoi SIGKILL daca procesul nu se opreste."),
        ("RESTART", "name", "Oprire urmata de pornire."),
        ("LOGS", "name, lines", "Citeste ultimele linii din fisierul de log."),
        ("METRICS", "name", "Returneaza PID, status, memorie si restarturi."),
        ("ALERTS", "-", "Returneaza istoricul alertelor."),
    ]

    for row in rows:
        cells = table.add_row().cells
        for i, value in enumerate(row):
            set_cell_margins(cells[i])
            cells[i].text = value

    doc.add_paragraph()


def build_document():
    doc = Document()
    style_document(doc)

    title = doc.add_paragraph(style="Title")
    title.alignment = WD_ALIGN_PARAGRAPH.LEFT
    title.add_run("ProcWatch - Documentatie proiect si schita prezentare")

    add_body(doc, "Proiect individual pentru disciplina Sisteme de Operare, Anul II. Documentul descrie motivatia, arhitectura, componentele principale, mecanismele de sistem folosite si planul de prezentare.")

    add_heading(doc, "1. Contextul proiectului", 1)
    add_body(doc, "ProcWatch este un process manager minimal scris in C. Scopul proiectului este sa demonstreze folosirea concreta a serviciilor sistemului de operare pentru pornirea, oprirea, supravegherea si comunicarea cu procese externe.")
    add_body(doc, "Proiectul este gandit ca un MVP functional, nu ca o alternativa completa la systemd, supervisord sau PM2. Accentul este pus pe mecanismele OS si pe intelegerea clara a fluxului: configurare, pornire proces, capturare loguri, monitorizare, alerte si control prin IPC.")

    add_heading(doc, "2. Motivatia personala", 1)
    add_body(doc, "Folosesc frecvent managerul PM2 pentru procese Node.js atunci cand fac deploy la aplicatii web, dar nu mi-am pus problema in detaliu cum functioneaza intern un astfel de manager de procese.")
    add_body(doc, "Din acest motiv, am decis sa fac o implementare manuala simplificata, folosind mecanisme de sistem precum fork(), execvp(), pipe(), dup2(), waitpid(), kill(), thread-uri POSIX, mutex-uri, condition variables si Unix domain sockets.")
    add_body(doc, "In plus, am adaugat un server MCP pentru ca daemonul sa poata fi controlat direct de un agent AI, fara o linie de comanda dedicata. Ideea este ca fluxul de dezvoltare si debug poate deveni mai rapid atunci cand un agent AI poate lista procesele, citi loguri, reporni servicii si verifica alerte autonom.")

    add_heading(doc, "3. Obiectivele proiectului", 1)
    add_bullet(doc, "Implementarea unui daemon C care poate gestiona mai multe procese configurate.")
    add_bullet(doc, "Pornirea proceselor cu fork() si execvp(), pe baza unui fisier de configurare.")
    add_bullet(doc, "Capturarea stdout/stderr prin pipe-uri si scrierea outputului in fisiere de log.")
    add_bullet(doc, "Detectarea proceselor terminate si repornirea automata pentru procesele marcate cu autorestart.")
    add_bullet(doc, "Monitorizarea memoriei folosind /proc/[pid]/status.")
    add_bullet(doc, "Folosirea mutex-urilor pentru date comune si a unei condition variable pentru coada de alerte.")
    add_bullet(doc, "Expunerea controlului prin Unix domain socket si integrarea cu un server MCP Python.")

    add_heading(doc, "4. Arhitectura generala", 1)
    add_body(doc, "Sistemul are doua componente principale: daemonul ProcWatch scris in C si serverul MCP scris in Python. MCP-ul nu controleaza direct procesele, ci trimite comenzi catre daemon prin Unix socket.")
    add_code_block(doc, """[ Codex / Antigravity / MCP Client ]
              |
              | MCP protocol prin stdio
              v
       [ mcp_server/server.py ]
              |
              | Unix domain socket: /tmp/procwatch.sock
              v
          [ procwatch daemon C ]
          /        |          \\
         /         |           \\
 [python_worker] [crash_worker] [c_worker]""")
    add_body(doc, "Daemonul ramane componenta centrala. El detine lista proceselor, porneste si opreste procese, citeste loguri, monitorizeaza resurse si raspunde la comenzi.")

    add_heading(doc, "5. Componentele principale ale proiectului", 1)
    add_heading(doc, "5.1 Structuri de date principale", 2)
    add_body(doc, "Structura Process retine configuratia si starea runtime a unui proces: nume, comanda, autostart, autorestart, fisier de log, prag de memorie, PID, status, numar de restarturi si timpul de pornire.")
    add_body(doc, "Structura Alert descrie o alerta simpla: timestamp, numele procesului si mesajul alertei. Structura LogThreadArgs este folosita pentru a transmite catre thread-ul de loguri capatul de citire al pipe-ului si fisierul de log.")

    add_heading(doc, "5.2 Config parser", 2)
    add_body(doc, "Fisierul procwatch.conf contine cate un bloc [process] pentru fiecare proces. Parserul citeste linie cu linie, elimina spatiile inutile si completeaza lista globala processes[]. Formatul este intentionat simplu pentru a pastra proiectul usor de explicat.")

    add_heading(doc, "5.3 Lifecycle procese", 2)
    add_body(doc, "Functiile start_process_index(), stop_process_index() si restart_process_by_name() gestioneaza ciclul de viata al proceselor. La start se creeaza pipe-ul, se face fork(), copilul redirectioneaza stdout/stderr cu dup2(), apoi executa programul cu execvp(). Parintele salveaza PID-ul si porneste un thread pentru capturarea logurilor.")
    add_body(doc, "La stop, daemonul trimite SIGTERM si asteapta cateva secunde cu waitpid(..., WNOHANG). Daca procesul nu se opreste, trimite SIGKILL. Restartul este implementat simplu ca stop urmat de start.")

    add_heading(doc, "5.4 Capturare loguri", 2)
    add_body(doc, "Pentru fiecare proces pornit, daemonul creeaza un thread log_capture_thread(). Acesta citeste din capatul de citire al pipe-ului si scrie textul intr-un fisier de log. Astfel, procesul copil scrie normal pe stdout/stderr, dar daemonul poate pastra outputul pentru comanda LOGS.")

    add_heading(doc, "5.5 Monitorizare resurse", 2)
    add_body(doc, "Thread-ul monitor_thread() parcurge periodic procesele care ruleaza si citeste memoria folosita din /proc/[pid]/status. Valoarea VmRSS este transformata din KB in MB si salvata in campul last_mem_mb al procesului.")
    add_body(doc, "Daca memoria depaseste mem_threshold_mb, monitorul genereaza o alerta cu push_alert().")

    add_heading(doc, "5.6 Coada de alerte", 2)
    add_body(doc, "Sistemul de alerte foloseste modelul producator-consumator. monitor_thread() este producatorul: pune alerte in alert_queue. alert_consumer_thread() este consumatorul: asteapta cu pthread_cond_wait() pana cand exista o alerta disponibila.")
    add_body(doc, "Accesul la coada si la istoricul alertelor este protejat cu alert_lock. Condition variable-ul alert_available trezeste thread-ul consumator doar cand exista ceva de procesat.")

    add_heading(doc, "5.7 Detectare crash si autorestart", 2)
    add_body(doc, "Thread-ul reaper_thread() verifica periodic daca a murit vreun proces copil folosind waitpid(-1, &status, WNOHANG). Daca procesul terminat are autorestart activ si nu a fost oprit intentionat, daemonul il porneste din nou.")

    add_heading(doc, "5.8 IPC prin Unix socket", 2)
    add_body(doc, "run_ipc_server() creeaza un Unix domain socket la /tmp/procwatch.sock. Clientii locali pot trimite comenzi text, iar daemonul raspunde cu JSON simplu. Aceasta este componenta principala de comunicare intre procese.")
    add_command_table(doc)

    add_heading(doc, "5.9 Server MCP", 2)
    add_body(doc, "Serverul mcp_server/server.py foloseste SDK-ul MCP si expune functii de tip tool: list_processes(), start_process(), stop_process(), restart_process(), get_logs(), get_metrics() si get_alerts(). Fiecare tool trimite o comanda text catre socket-ul daemonului si returneaza raspunsul primit.")

    add_heading(doc, "6. Explicatie tehnica a fluxului principal", 1)
    add_body(doc, "La pornire, main() citeste fisierul de configurare, afiseaza procesele incarcate si porneste trei thread-uri principale: monitor_thread, reaper_thread si alert_consumer_thread.")
    add_body(doc, "Dupa aceea, start_autostart_processes() porneste procesele care au autostart = true. In final, run_ipc_server() ramane blocat in accept(), asteptand comenzi de la MCP server sau de la un client local.")
    add_body(doc, "Fluxul pentru START este: comanda primita pe socket -> handle_command() -> start_process_by_name() -> start_process_index() -> pipe() -> fork() -> dup2() -> execvp().")
    add_body(doc, "Fluxul pentru STOP este: comanda primita pe socket -> handle_command() -> stop_process_by_name() -> stop_process_index() -> kill(SIGTERM) -> waitpid() -> eventual kill(SIGKILL).")
    add_body(doc, "Fluxul pentru crash este diferit: procesul copil se termina singur, reaper_thread() observa evenimentul cu waitpid(), marcheaza procesul ca oprit si il reporneste daca autorestart este activ.")

    add_heading(doc, "7. Sincronizare si concurenta", 1)
    add_body(doc, "Programul este concurent deoarece mai multe thread-uri acceseaza aceleasi date globale. De exemplu, serverul IPC poate porni sau opri un proces in timp ce monitor_thread citeste informatii despre acelasi proces.")
    add_body(doc, "Pentru lista globala de procese se foloseste process_lock. Acest mutex protejeaza accesul la PID, status, restart_count, last_mem_mb si alte campuri din processes[].")
    add_body(doc, "Pentru alerte se foloseste alert_lock, iar alert_available este condition variable-ul care implementeaza asteptarea eficienta a consumatorului. Fara condition variable, thread-ul de alerting ar trebui sa verifice in bucla daca exista alerte, consumand CPU inutil.")

    add_heading(doc, "8. Scenariu de demo", 1)
    add_number(doc, "Compilez procesul C de test si daemonul ProcWatch.")
    add_number(doc, "Pornesc daemonul cu ./procwatch procwatch.conf.")
    add_number(doc, "Folosesc MCP pentru list_processes() si arat procesele python_worker, crash_worker si c_worker.")
    add_number(doc, "Arat ca python_worker ruleaza si scrie periodic loguri.")
    add_number(doc, "Arat ca crash_worker se opreste singur si este repornit automat, crescand restart_count.")
    add_number(doc, "Pornesc manual c_worker prin start_process(\"c_worker\").")
    add_number(doc, "Citesc loguri cu get_logs(\"python_worker\", 20).")
    add_number(doc, "Oprire controlata prin stop_process() sau QUIT.")

    add_heading(doc, "9. Schita prezentarii", 1)
    add_body(doc, "1 minut: motivatia personala si legatura cu PM2, deploy si process management.")
    add_body(doc, "2 minute: arhitectura generala, explicand rolul daemonului C si al serverului MCP.")
    add_body(doc, "3 minute: explicatie tehnica pe mecanisme OS: fork, execvp, pipe, dup2, waitpid, kill, /proc si Unix socket.")
    add_body(doc, "2 minute: partea de concurenta: thread-uri, process_lock, alert_lock si condition variable.")
    add_body(doc, "3 minute: demo live cu listare procese, logs, autorestart si comenzi prin MCP.")
    add_body(doc, "1 minut: limitari MVP si posibile imbunatatiri.")

    add_heading(doc, "10. Limitari si dezvoltari viitoare", 1)
    add_body(doc, "ProcWatch este un MVP academic. Nu implementeaza un parser complet de shell pentru comenzi cu ghilimele complexe, nu are autentificare pe socket, nu are UI web si nu pastreaza persistent starea proceselor dupa crash-ul daemonului.")
    add_body(doc, "Extensii posibile ar fi: daemonizare completa cu setsid(), parser de comenzi mai robust, monitorizare CPU, fisiere de configurare reloadabile prin SIGHUP, CLI dedicat procwatchctl si autentificare pentru socket.")

    add_heading(doc, "11. Concluzie", 1)
    add_body(doc, "ProcWatch demonstreaza intr-un proiect compact mecanisme importante din zona Sistemelor de Operare: procese, semnale, pipe-uri, thread-uri, sincronizare si IPC. Integrarea MCP adauga o componenta moderna, permitand controlul proceselor printr-un agent AI, dar nucleul proiectului ramane daemonul C si interactiunea directa cu serviciile sistemului de operare.")

    doc.save(OUT)


if __name__ == "__main__":
    build_document()
