"""Small independent GUI for the existing IoT Monitor AT validation project."""
import os
import queue
import subprocess
import sys
import threading
import tkinter as tk
from datetime import datetime
from pathlib import Path
from tkinter import ttk, messagebox, filedialog

from at_client import ATClient
from serial.tools import list_ports

ROOT = Path(__file__).resolve().parent
REPORTS = ROOT / 'reports'
QUICK_COMMANDS = ('AT', 'ATI', 'AT+GMR', 'AT+WIFI?', 'AT+IP?', 'AT+RSSI?',
                  'AT+MQTT?', 'AT+TEMP?', 'AT+HUM?', 'AT+INTERVAL?',
                  'AT+INTERVAL=10', 'AT+SLEEP?', 'AT+INVALID')


class SerialTool(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title('IoT Serial Test Tool')
        self.geometry('1000x720')
        self.minsize(760, 560)
        self.client = None
        self.busy = False
        self.events = queue.Queue()
        self.report = REPORTS / 'report.html'
        self.port = tk.StringVar()
        self.baud = tk.StringVar(value='115200')
        self.command = tk.StringVar(value='AT')
        self.broker = tk.StringVar(value='127.0.0.1')
        self.mqtt_port = tk.StringVar(value='1884')
        self.verify_mqtt = tk.BooleanVar(value=False)
        self.status = tk.StringVar(value='Disconnected')
        self.summary = tk.StringVar(value='No test run yet')
        self.manual_result = tk.StringVar(value='No command sent')
        self.build_ui()
        self.refresh_ports()
        self.update_controls()
        self.protocol('WM_DELETE_WINDOW', self.on_close)
        self.after(50, self.process_events)

    def build_ui(self):
        self.columnconfigure(0, weight=1)
        self.rowconfigure(2, weight=1)
        header = ttk.Frame(self, padding=(16, 12))
        header.grid(row=0, column=0, sticky='ew')
        ttk.Label(header, text='IoT Serial Test Tool', font=('Segoe UI', 19, 'bold')).pack(anchor='w')
        ttk.Label(header, text='ESP32 / UART  ·  Manual commands and automated validation').pack(anchor='w')
        link = ttk.LabelFrame(self, text='Serial connection', padding=10)
        link.grid(row=1, column=0, padx=16, sticky='ew')
        ttk.Label(link, text='COM port').grid(row=0, column=0, padx=(0, 5))
        self.ports = ttk.Combobox(link, textvariable=self.port, width=13, state='readonly')
        self.ports.grid(row=0, column=1, padx=5)
        self.refresh_button = ttk.Button(link, text='Refresh', command=self.refresh_ports)
        self.refresh_button.grid(row=0, column=2, padx=5)
        ttk.Label(link, text='Baud').grid(row=0, column=3, padx=(15, 5))
        self.bauds = ttk.Combobox(link, textvariable=self.baud, values=('9600','57600','115200','230400'), width=10, state='readonly')
        self.bauds.grid(row=0, column=4, padx=5)
        self.connect_button = ttk.Button(link, text='Connect', command=self.connect)
        self.connect_button.grid(row=0, column=5, padx=5)
        self.disconnect_button = ttk.Button(link, text='Disconnect', command=self.disconnect)
        self.disconnect_button.grid(row=0, column=6, padx=5)
        ttk.Label(link, textvariable=self.status).grid(row=1, column=0, columnspan=7, sticky='w', pady=(8, 0))
        self.tabs = ttk.Notebook(self)
        self.tabs.grid(row=2, column=0, padx=16, pady=12, sticky='nsew')
        manual = ttk.Frame(self.tabs, padding=10)
        auto = ttk.Frame(self.tabs, padding=10)
        self.tabs.add(manual, text='Manual AT terminal')
        self.tabs.add(auto, text='Automated tests')
        manual.columnconfigure(0, weight=1)
        manual.rowconfigure(1, weight=1)
        bar = ttk.Frame(manual)
        bar.grid(row=0, column=0, sticky='ew', pady=(0, 8))
        ttk.Label(bar, text='Command presets:').pack(side='left')
        self.presets = ttk.Combobox(bar, values=QUICK_COMMANDS, width=25, state='readonly')
        self.presets.pack(side='left', padx=8)
        self.presets.bind('<<ComboboxSelected>>', lambda _: self.command.set(self.presets.get()))
        ttk.Button(bar, text='Save view', command=self.save_manual).pack(side='right')
        ttk.Button(bar, text='Clear view', command=lambda: self.clear(self.manual_log)).pack(side='right', padx=6)
        self.manual_log = self.make_log(manual, 1)
        line = ttk.Frame(manual)
        line.grid(row=2, column=0, sticky='ew', pady=8)
        line.columnconfigure(0, weight=1)
        self.entry = ttk.Entry(line, textvariable=self.command)
        self.entry.grid(row=0, column=0, sticky='ew', padx=(0, 8))
        self.entry.bind('<Return>', lambda _: self.send())
        self.send_button = ttk.Button(line, text='Send AT', command=self.send)
        self.send_button.grid(row=0, column=1)
        ttk.Label(manual, textvariable=self.manual_result).grid(row=3, column=0, sticky='w')
        ttk.Label(manual, text='Manual mode: you judge the response. CR+LF, 8N1, no flow control.').grid(row=4, column=0, sticky='w', pady=(5,0))
        auto.columnconfigure(0, weight=1)
        auto.rowconfigure(3, weight=1)
        settings = ttk.Frame(auto)
        settings.grid(row=0, column=0, sticky='ew', pady=(0, 8))
        self.mqtt_check = ttk.Checkbutton(settings, text='Verify MQTT delivery', variable=self.verify_mqtt, command=self.update_controls)
        self.mqtt_check.pack(side='left')
        ttk.Label(settings, text='Broker').pack(side='left', padx=(12, 4))
        self.broker_entry = ttk.Entry(settings, textvariable=self.broker, width=20)
        self.broker_entry.pack(side='left')
        ttk.Label(settings, text='Port').pack(side='left', padx=(12, 4))
        self.mqtt_entry = ttk.Entry(settings, textvariable=self.mqtt_port, width=7)
        self.mqtt_entry.pack(side='left')
        controls = ttk.Frame(auto)
        controls.grid(row=1, column=0, sticky='ew', pady=(0, 8))
        self.run_button = ttk.Button(controls, text='Run all tests', command=self.run_tests)
        self.run_button.pack(side='left')
        self.report_button = ttk.Button(controls, text='Open HTML report', command=lambda: self.open_path(self.report))
        self.report_button.pack(side='left', padx=6)
        self.log_button = ttk.Button(controls, text='Open UART log', command=lambda: self.open_path(REPORTS / 'uart.log'))
        self.log_button.pack(side='left')
        ttk.Label(auto, textvariable=self.summary, font=('Segoe UI', 11, 'bold')).grid(row=2, column=0, sticky='w', pady=(0, 8))
        self.auto_log = self.make_log(auto, 3)
        ttk.Label(auto, text='Tests use 115200 baud. Keep the broker running and Deep Sleep off.').grid(row=4, column=0, sticky='w', pady=(8,0))
        ttk.Label(self, text='Independent demonstration tool  |  Existing Python test suite', padding=(16, 0, 16, 10)).grid(row=3, column=0, sticky='w')

    def make_log(self, parent, row):
        frame = ttk.Frame(parent)
        frame.grid(row=row, column=0, sticky='nsew')
        frame.columnconfigure(0, weight=1)
        frame.rowconfigure(0, weight=1)
        log = tk.Text(frame, wrap='word', bg='#17212b', fg='#e0e8ef', insertbackground='white', font=('Consolas', 10), state='disabled', padx=10, pady=8)
        log.grid(row=0, column=0, sticky='nsew')
        scroll = ttk.Scrollbar(frame, orient='vertical', command=log.yview)
        scroll.grid(row=0, column=1, sticky='ns')
        log.configure(yscrollcommand=scroll.set)
        for tag, color in [('tx','#8bc9ff'), ('rx','#a5e5cf'), ('error','#ffb1a8'), ('ok','#9de8ae'), ('note','#b5c4d1')]:
            log.tag_configure(tag, foreground=color)
        return log

    @staticmethod
    def append(log, text, tag='note'):
        log.configure(state='normal')
        log.insert('end', text.rstrip('\n') + '\n', tag)
        log.see('end')
        log.configure(state='disabled')

    @staticmethod
    def clear(log):
        log.configure(state='normal')
        log.delete('1.0', 'end')
        log.configure(state='disabled')

    def manual_line(self, direction, message, tag='note'):
        line = f'{datetime.now().isoformat(timespec="milliseconds", sep=" ")} [{direction}] {message}'
        self.append(self.manual_log, line, tag)
        try:
            REPORTS.mkdir(exist_ok=True)
            with (REPORTS / 'manual_uart.log').open('a', encoding='utf-8') as file:
                file.write(line + '\n')
        except OSError as exc:
            self.append(self.manual_log, f'Cannot save log: {exc}', 'error')

    def refresh_ports(self):
        try:
            found = list(list_ports.comports())
            self.ports['values'] = [p.device for p in found]
            if self.port.get() not in self.ports['values']:
                preferred = next((p.device for p in found if p.vid is not None), '')
                self.port.set(preferred or (found[0].device if found else ''))
        except Exception as exc:
            messagebox.showerror('Port scan failed', str(exc), parent=self)

    def update_controls(self):
        connected = self.client is not None
        idle = not self.busy
        for control in (self.ports, self.bauds):
            control.configure(state='readonly' if idle and not connected else 'disabled')
        self.refresh_button.configure(state='normal' if idle and not connected else 'disabled')
        self.connect_button.configure(state='normal' if idle and not connected else 'disabled')
        self.disconnect_button.configure(state='normal' if idle and connected else 'disabled')
        self.send_button.configure(state='normal' if idle and connected else 'disabled')
        self.entry.configure(state='normal' if idle and connected else 'disabled')
        self.run_button.configure(state='normal' if idle else 'disabled')
        self.report_button.configure(state='normal' if idle and self.report.is_file() else 'disabled')
        self.log_button.configure(state='normal' if idle and (REPORTS / 'uart.log').is_file() else 'disabled')
        self.mqtt_check.configure(state='normal' if idle else 'disabled')
        for entry in (self.broker_entry, self.mqtt_entry):
            entry.configure(state='normal' if idle and self.verify_mqtt.get() else 'disabled')

    def start_job(self, job):
        self.busy = True
        self.update_controls()
        threading.Thread(target=job, daemon=True).start()

    def connect(self):
        if self.busy or self.client:
            return
        port, baud = self.port.get(), int(self.baud.get())
        if not port:
            messagebox.showwarning('Serial connection', 'Select a COM port first.', parent=self)
            return
        self.status.set(f'Opening {port}...')
        def job():
            try:
                client = ATClient(port, baudrate=baud)
                self.events.put(('connected', (client, port, baud)))
            except Exception as exc:
                self.events.put(('connection_error', str(exc)))
        self.start_job(job)

    def disconnect(self):
        if self.busy or not self.client:
            return
        try:
            self.client.close()
        except Exception as exc:
            self.manual_line('ERROR', str(exc), 'error')
            messagebox.showerror('Disconnect failed', str(exc), parent=self)
            return
        self.client = None
        self.status.set('Disconnected')
        self.manual_line('SYS', 'Serial port closed')
        self.update_controls()

    def send(self):
        if self.busy or not self.client:
            return
        command = self.command.get().strip()
        if not command.startswith('AT') or not command.isascii() or any(c in command for c in '\r\n'):
            messagebox.showwarning('Invalid command', 'Enter one ASCII command starting with AT.', parent=self)
            return
        client = self.client
        self.manual_line('TX', command, 'tx')
        self.manual_result.set('Waiting for response...')
        def job():
            try:
                response = client.command(command)
                self.events.put(('response', response))
            except Exception as exc:
                self.events.put(('send_error', str(exc)))
        self.start_job(job)

    def run_tests(self):
        if self.busy:
            return
        port = self.port.get()
        if not port:
            messagebox.showwarning('Tests', 'Select a COM port first.', parent=self)
            return
        if self.baud.get() != '115200':
            messagebox.showwarning('Tests', 'The existing test suite requires 115200 baud.', parent=self)
            return
        args = [sys.executable, '-u', '-m', 'pytest', 'test_module.py', '-v', '--port', port,
                '--html=reports/report.html', '--self-contained-html', '--color=no']
        if self.verify_mqtt.get():
            broker = self.broker.get().strip()
            try:
                mqtt_port = int(self.mqtt_port.get())
                if not broker or not 1 <= mqtt_port <= 65535:
                    raise ValueError()
            except ValueError:
                messagebox.showwarning('MQTT', 'Enter a broker host and port (1–65535).', parent=self)
                return
            args.extend(['--broker', broker, '--mqtt-port', str(mqtt_port)])
        if self.client:
            self.disconnect()  # pytest must own the COM port exclusively
            if self.client:
                return
        try:
            REPORTS.mkdir(exist_ok=True)
            # Do not display a stale report as the result of a new run.
            self.report.unlink(missing_ok=True)
        except OSError as exc:
            messagebox.showerror('Reports', str(exc), parent=self)
            return
        self.clear(self.auto_log)
        self.append(self.auto_log, f'Running: pytest test_module.py -v --port {port}')
        self.status.set(f'{port} reserved for automated testing')
        self.summary.set('Tests running...')
        def job():
            try:
                env = dict(os.environ, PYTHONIOENCODING='utf-8', PYTHONUNBUFFERED='1')
                flags = getattr(subprocess, 'CREATE_NO_WINDOW', 0)
                with subprocess.Popen(args, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                      text=True, encoding='utf-8', errors='replace', env=env, creationflags=flags) as proc:
                    summary = ''
                    for line in proc.stdout:
                        self.events.put(('pytest_line', line.rstrip()))
                        if line.startswith('=') and any(word in line for word in (' passed', ' failed', ' skipped', ' error', 'no tests ran')):
                            summary = line.strip('= \r\n')
                    code = proc.wait()
                self.events.put(('pytest_done', (code, summary)))
            except Exception as exc:
                self.events.put(('pytest_error', str(exc)))
        self.start_job(job)

    def process_events(self):
        while True:
            try:
                event, data = self.events.get_nowait()
            except queue.Empty:
                break
            if event == 'pytest_line':
                tag = 'error' if ('FAILED' in data or 'ERROR' in data) else 'ok' if 'PASSED' in data else 'note'
                self.append(self.auto_log, data, tag)
                continue
            self.busy = False
            if event == 'connected':
                self.client, port, baud = data
                self.status.set(f'Connected: {port} / {baud} baud')
                self.manual_line('SYS', f'Opened {port} at {baud} baud')
            elif event == 'connection_error':
                self.status.set('Disconnected — connection failed')
                self.manual_line('ERROR', data, 'error')
                messagebox.showerror('Serial connection failed', data + '\n\nClose other serial terminals and retry.', parent=self)
            elif event == 'response':
                for line in data.lines:
                    self.manual_line('RX', line, 'rx')
                self.manual_line('RX', data.status, 'ok' if data.status == 'OK' else 'error')
                self.manual_result.set(f'Response: {data.status} | {data.elapsed_ms} ms')
                if data.status == 'TIMEOUT':
                    self.disconnect()
                    self.manual_result.set('TIMEOUT — port closed; check device readiness before reconnecting')
            elif event == 'send_error':
                self.manual_line('ERROR', data, 'error')
                self.manual_result.set('Serial communication error')
                self.disconnect()
            elif event == 'pytest_done':
                code, summary = data
                self.summary.set((summary or 'No complete test summary') + f' | exit code {code}')
                self.status.set('Disconnected — automated testing finished')
            elif event == 'pytest_error':
                self.append(self.auto_log, data, 'error')
                self.summary.set('Could not execute tests')
                self.status.set('Disconnected')
            self.update_controls()
        self.after(50, self.process_events)

    def save_manual(self):
        path = filedialog.asksaveasfilename(parent=self, defaultextension='.log', filetypes=[('Log files','*.log'),('Text files','*.txt')], initialfile='manual_session.log')
        if path:
            try:
                Path(path).write_text(self.manual_log.get('1.0', 'end-1c'), encoding='utf-8')
            except OSError as exc:
                messagebox.showerror('Save failed', str(exc), parent=self)

    def open_path(self, path):
        if not path.is_file():
            messagebox.showinfo('File not found', str(path), parent=self)
            return
        try:
            if sys.platform == 'win32':
                os.startfile(str(path))
            elif sys.platform == 'darwin':
                subprocess.Popen(['open', str(path)])
            else:
                subprocess.Popen(['xdg-open', str(path)])
        except OSError as exc:
            messagebox.showerror('Open failed', str(exc), parent=self)

    def on_close(self):
        if self.busy:
            messagebox.showinfo('Operation in progress', 'Wait for the current command or test run to finish before closing.', parent=self)
            return
        self.disconnect()
        if not self.client:
            self.destroy()


if __name__ == '__main__':
    SerialTool().mainloop()
