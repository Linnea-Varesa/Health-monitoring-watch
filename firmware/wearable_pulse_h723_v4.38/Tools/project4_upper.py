#!/usr/bin/env python3
"""Project 4 wearable single-channel pulse/pressure upper computer.

Firmware target: P4_MAIN_V4.0_SYNC_GUI
Measurement: coherent 1-kHz I/Q demodulation of the DDS_v -> sensor -> Input_v path.
"""
import csv
import datetime as dt
import math
import queue
import threading
import tkinter as tk
from collections import deque
from pathlib import Path
from tkinter import filedialog, messagebox, ttk
from typing import Any
import serial
from serial import SerialException
from serial.tools import list_ports
import matplotlib as mpl
from matplotlib import font_manager
from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg, NavigationToolbar2Tk
from matplotlib.figure import Figure
BAUD = 115200
WINDOW_SECONDS = 20.0
MAX_POINTS = 1500

def configure_chinese_font():
    """Load a real Chinese font file so Matplotlib never renders tofu squares."""
    candidates = [Path('C:\\Windows\\Fonts\\msyh.ttc'), Path('C:\\Windows\\Fonts\\msyhbd.ttc'), Path('C:\\Windows\\Fonts\\simhei.ttf'), Path('C:\\Windows\\Fonts\\simsun.ttc')]
    for path in candidates:
        if path.exists():
            prop = font_manager.FontProperties(fname=str(path))
            mpl.rcParams['font.family'] = prop.get_name()
            mpl.rcParams['font.sans-serif'] = [prop.get_name()]
            mpl.rcParams['axes.unicode_minus'] = False
            return prop
    mpl.rcParams['font.sans-serif'] = ['Microsoft YaHei', 'SimHei', 'Noto Sans CJK SC', 'DejaVu Sans']
    mpl.rcParams['axes.unicode_minus'] = False
    return font_manager.FontProperties(family=mpl.rcParams['font.sans-serif'])
MPL_FONT = configure_chinese_font()

class SerialWorker(threading.Thread):

    def __init__(self, ser, out_queue, stop_event):
        super().__init__(daemon=True)
        self.ser = ser
        self.out_queue = out_queue
        self.stop_event = stop_event

    def run(self):
        while not self.stop_event.is_set():
            try:
                raw = self.ser.readline()
                if not raw:
                    continue
                text = raw.decode('ascii', errors='ignore').strip()
                if text:
                    self.out_queue.put(text)
            except (SerialException, OSError) as exc:
                self.out_queue.put(f'__SERIAL_ERROR__:{exc}')
                return

class Project4Upper(tk.Tk):

    def __init__(self):
        super().__init__()
        self.title('项目四｜可穿戴单通道脉搏测量系统 V4.1')
        self.geometry('1440x900')
        self.minsize(1180, 760)
        self.ser = None
        self.worker = None
        self.stop_event = threading.Event()
        self.rx_queue = queue.Queue()
        self.start_ms = None
        self.times = deque(maxlen=MAX_POINTS)
        self.carrier_values = deque(maxlen=MAX_POINTS)
        self.zero_values = deque(maxlen=MAX_POINTS)
        self.full_values = deque(maxlen=MAX_POINTS)
        self.raw_delta = deque(maxlen=MAX_POINTS)
        self.filtered_delta = deque(maxlen=MAX_POINTS)
        self.pulse_values = deque(maxlen=MAX_POINTS)
        self.threshold_values = deque(maxlen=MAX_POINTS)
        self.last_data = {}
        self.csv_file = None
        self.csv_writer = None
        self.csv_path = None
        self.port_var = tk.StringVar()
        self.connection_var = tk.StringVar(value='未连接')
        self.fw_var = tk.StringVar(value='--')
        self.sensor_var = tk.StringVar(value='未检测')
        self.pressure_var = tk.StringVar(value='未标定')
        self.carrier_var = tk.StringVar(value='--')
        self.delta_var = tk.StringVar(value='--')
        self.zero_var = tk.StringVar(value='--')
        self.full_var = tk.StringVar(value='--')
        self.selftest_var = tk.StringVar(value='未执行')
        self.bpm_var = tk.StringVar(value='--')
        self.quality_var = tk.StringVar(value='--')
        self.adc_var = tk.StringVar(value='--')
        self.sync_var = tk.StringVar(value='--')
        self.flags_var = tk.StringVar(value='0x0000')
        self.record_var = tk.StringVar(value='未记录')
        self.tip_var = tk.StringVar(value='先连接采集板，再点击“重新检测与归零”。')
        self._build_style()
        self._build_ui()
        self.refresh_ports()
        self.after(50, self._poll)
        self.protocol('WM_DELETE_WINDOW', self.on_close)

    def _build_style(self):
        style = ttk.Style(self)
        try:
            style.theme_use('vista')
        except tk.TclError:
            pass
        base = 'Microsoft YaHei UI'
        style.configure('Title.TLabel', font=(base, 18, 'bold'))
        style.configure('Subtitle.TLabel', font=(base, 10))
        style.configure('CardTitle.TLabel', font=(base, 9))
        style.configure('CardValue.TLabel', font=(base, 16, 'bold'))
        style.configure('Status.TLabel', font=(base, 11, 'bold'))
        style.configure('Good.TLabel', font=(base, 16, 'bold'), foreground='#14833b')
        style.configure('Bad.TLabel', font=(base, 16, 'bold'), foreground='#c62828')
        style.configure('Pending.TLabel', font=(base, 16, 'bold'), foreground='#b26a00')
        style.configure('Control.TButton', font=(base, 9), padding=(9, 6))
        style.configure('Primary.TButton', font=(base, 9, 'bold'), padding=(10, 7))
        style.configure('TLabel', font=(base, 9))
        style.configure('TLabelframe.Label', font=(base, 9, 'bold'))

    def _build_ui(self):
        outer = ttk.Frame(self, padding=10)
        outer.pack(fill='both', expand=True)
        outer.columnconfigure(0, weight=1)
        outer.rowconfigure(3, weight=1)
        header = ttk.Frame(outer)
        header.grid(row=0, column=0, sticky='ew', pady=(0, 6))
        header.columnconfigure(1, weight=1)
        ttk.Label(header, text='可穿戴单通道脉搏测量系统', style='Title.TLabel').grid(row=0, column=0, sticky='w')
        ttk.Label(header, text='DDS_v → 压力传感器 → Input_v → U24 → ADS8685｜1 kHz 同步 I/Q 解调', style='Subtitle.TLabel').grid(row=1, column=0, sticky='w')
        ttk.Label(header, textvariable=self.connection_var, style='Status.TLabel').grid(row=0, column=2, rowspan=2, sticky='e')
        connection = ttk.LabelFrame(outer, text='连接与控制', padding=(9, 7))
        connection.grid(row=1, column=0, sticky='ew', pady=(0, 6))
        for c in range(12):
            connection.columnconfigure(c, weight=0)
        connection.columnconfigure(11, weight=1)
        ttk.Label(connection, text='串口').grid(row=0, column=0, padx=(0, 5), pady=2)
        self.port_combo = ttk.Combobox(connection, textvariable=self.port_var, width=12, state='readonly')
        self.port_combo.grid(row=0, column=1, padx=(0, 5), pady=2)
        ttk.Button(connection, text='刷新串口', style='Control.TButton', command=self.refresh_ports).grid(row=0, column=2, padx=3, pady=2)
        self.connect_btn = ttk.Button(connection, text='连接', style='Primary.TButton', command=self.toggle_connection)
        self.connect_btn.grid(row=0, column=3, padx=(3, 12), pady=2)
        ttk.Separator(connection, orient='vertical').grid(row=0, column=4, rowspan=2, sticky='ns', padx=6)
        ttk.Button(connection, text='开始采集', style='Control.TButton', command=lambda: self.send_command('START')).grid(row=0, column=5, padx=3, pady=2)
        ttk.Button(connection, text='停止采集', style='Control.TButton', command=lambda: self.send_command('STOP')).grid(row=0, column=6, padx=3, pady=2)
        ttk.Button(connection, text='查询状态', style='Control.TButton', command=self.query_status).grid(row=0, column=7, padx=3, pady=2)
        ttk.Button(connection, text='检测传感器', style='Control.TButton', command=self.do_selftest).grid(row=0, column=8, padx=3, pady=2)
        ttk.Button(connection, text='无压力归零', style='Control.TButton', command=self.do_zero).grid(row=0, column=9, padx=3, pady=2)
        ttk.Button(connection, text='满量程标定', style='Control.TButton', command=self.do_full).grid(row=0, column=10, padx=3, pady=2)
        ttk.Button(connection, text='重新检测与归零', style='Primary.TButton', command=self.do_reset_measurement).grid(row=1, column=5, padx=3, pady=2)
        ttk.Button(connection, text='清除标定', style='Control.TButton', command=self.do_clear_cal).grid(row=1, column=6, padx=3, pady=2)
        ttk.Button(connection, text='清空曲线', style='Control.TButton', command=self.clear_plot).grid(row=1, column=7, padx=3, pady=2)
        self.record_btn = ttk.Button(connection, text='开始记录 CSV', style='Control.TButton', command=self.toggle_record)
        self.record_btn.grid(row=1, column=8, padx=3, pady=2)
        ttk.Button(connection, text='脉搏向上', style='Control.TButton', command=lambda: self.send_command('POL=UP')).grid(row=1, column=9, padx=3, pady=2)
        ttk.Button(connection, text='脉搏向下', style='Control.TButton', command=lambda: self.send_command('POL=DOWN')).grid(row=1, column=10, padx=3, pady=2)
        tip = ttk.LabelFrame(outer, text='操作提示', padding=(9, 5))
        tip.grid(row=2, column=0, sticky='ew', pady=(0, 6))
        ttk.Label(tip, textvariable=self.tip_var).pack(anchor='w')
        notebook = ttk.Notebook(outer)
        notebook.grid(row=3, column=0, sticky='nsew')
        monitor_tab = ttk.Frame(notebook, padding=8)
        log_tab = ttk.Frame(notebook, padding=8)
        notebook.add(monitor_tab, text='实时监测')
        notebook.add(log_tab, text='通信日志')
        monitor_tab.columnconfigure(1, weight=1)
        monitor_tab.rowconfigure(0, weight=1)
        side = ttk.Frame(monitor_tab, width=315)
        side.grid(row=0, column=0, sticky='nsw', padx=(0, 8))
        side.grid_propagate(False)
        side.columnconfigure(0, weight=1)
        side.columnconfigure(1, weight=1)
        self.sensor_value_label = self._card(side, 0, 0, '传感器状态', self.sensor_var, 'Pending.TLabel')
        self._card(side, 0, 1, '压力/相对量', self.pressure_var)
        self._card(side, 1, 0, '同步载波幅值', self.carrier_var)
        self._card(side, 1, 1, '滤波压力变化', self.delta_var)
        self._card(side, 2, 0, '零点载波', self.zero_var)
        self._card(side, 2, 1, '满量程载波', self.full_var)
        self._card(side, 3, 0, '脉搏 BPM', self.bpm_var)
        self._card(side, 3, 1, '信号质量', self.quality_var)
        detail = ttk.LabelFrame(side, text='同步解调与诊断', padding=9)
        detail.grid(row=4, column=0, columnspan=2, sticky='new', pady=(8, 0))
        detail.columnconfigure(1, weight=1)
        for r, (name, var) in enumerate([('传感器自检', self.selftest_var), ('I/Q 与相位箱', self.sync_var), ('ADC 原始统计', self.adc_var), ('状态位', self.flags_var), ('固件', self.fw_var), ('记录', self.record_var)]):
            ttk.Label(detail, text=name).grid(row=r, column=0, sticky='w', pady=3)
            ttk.Label(detail, textvariable=var, wraplength=190, justify='right').grid(row=r, column=1, sticky='e', padx=(8, 0), pady=3)
        chart_frame = ttk.LabelFrame(monitor_tab, text='实时曲线（载波、压力变化和脉搏分开显示）', padding=5)
        chart_frame.grid(row=0, column=1, sticky='nsew')
        chart_frame.rowconfigure(0, weight=1)
        chart_frame.columnconfigure(0, weight=1)
        self.figure = Figure(figsize=(10.2, 7.2), dpi=100)
        self.ax_carrier = self.figure.add_subplot(311)
        self.ax_pressure = self.figure.add_subplot(312, sharex=self.ax_carrier)
        self.ax_pulse = self.figure.add_subplot(313, sharex=self.ax_carrier)
        self.figure.subplots_adjust(left=0.085, right=0.985, top=0.955, bottom=0.08, hspace=0.34)
        self.line_carrier, = self.ax_carrier.plot([], [], label='同步载波幅值')
        self.line_zero, = self.ax_carrier.plot([], [], linestyle='--', label='零点基线')
        self.line_full, = self.ax_carrier.plot([], [], linestyle=':', label='满量程参考')
        self.ax_carrier.set_ylabel('幅值 / ADC计数', fontproperties=MPL_FONT)
        self.carrier_title = self.ax_carrier.set_title('1 kHz 同步 I/Q 解调载波', fontproperties=MPL_FONT)
        self.ax_carrier.grid(True, alpha=0.25)
        self.ax_carrier.legend(loc='upper right', prop=MPL_FONT)
        self.line_raw, = self.ax_pressure.plot([], [], label='原始变化量')
        self.line_filtered, = self.ax_pressure.plot([], [], label='低通滤波压力')
        self.ax_pressure.set_ylabel('压力变化 / 计数', fontproperties=MPL_FONT)
        self.pressure_title = self.ax_pressure.set_title('压力变化', fontproperties=MPL_FONT)
        self.ax_pressure.grid(True, alpha=0.25)
        self.ax_pressure.legend(loc='upper right', prop=MPL_FONT)
        self.line_pulse, = self.ax_pulse.plot([], [], label='脉搏滤波')
        self.line_threshold, = self.ax_pulse.plot([], [], linestyle='--', label='检测阈值')
        self.ax_pulse.set_xlabel('时间 / s', fontproperties=MPL_FONT)
        self.ax_pulse.set_ylabel('脉搏信号', fontproperties=MPL_FONT)
        self.pulse_title = self.ax_pulse.set_title('脉搏检测', fontproperties=MPL_FONT)
        self.ax_pulse.grid(True, alpha=0.25)
        self.ax_pulse.legend(loc='upper right', prop=MPL_FONT)
        self.canvas = FigureCanvasTkAgg(self.figure, master=chart_frame)
        self.canvas.get_tk_widget().grid(row=0, column=0, sticky='nsew')
        toolbar = NavigationToolbar2Tk(self.canvas, chart_frame, pack_toolbar=False)
        toolbar.update()
        toolbar.grid(row=1, column=0, sticky='ew')
        log_tab.rowconfigure(0, weight=1)
        log_tab.columnconfigure(0, weight=1)
        self.log_text = tk.Text(log_tab, wrap='none', font=('Consolas', 10))
        self.log_text.grid(row=0, column=0, sticky='nsew')
        ybar = ttk.Scrollbar(log_tab, orient='vertical', command=self.log_text.yview)
        ybar.grid(row=0, column=1, sticky='ns')
        self.log_text.configure(yscrollcommand=ybar.set)

    def _card(self, parent, row, column, title, variable, value_style='CardValue.TLabel'):
        frame = ttk.LabelFrame(parent, padding=(8, 6))
        frame.grid(row=row, column=column, sticky='nsew', padx=3, pady=3)
        ttk.Label(frame, text=title, style='CardTitle.TLabel').pack(anchor='w')
        label = ttk.Label(frame, textvariable=variable, style=value_style)
        label.pack(anchor='w')
        return label

    def _set_sensor_state(self, state):
        self.sensor_var.set(state)
        if state == '已连接':
            self.sensor_value_label.configure(style='Good.TLabel')
        elif state in {'检测中…', '未检测'}:
            self.sensor_value_label.configure(style='Pending.TLabel')
        else:
            self.sensor_value_label.configure(style='Bad.TLabel')

    def refresh_ports(self):
        ports = [p.device for p in list_ports.comports()]
        self.port_combo['values'] = ports
        if self.port_var.get() not in ports:
            self.port_var.set(ports[0] if ports else '')

    def toggle_connection(self):
        if self.ser and self.ser.is_open:
            self.disconnect()
        else:
            self.connect()

    def connect(self):
        port = self.port_var.get().strip()
        if not port:
            messagebox.showwarning('未选择串口', '请先选择采集板对应的 COM 口。')
            return
        try:
            self.ser = serial.Serial(port, BAUD, timeout=0.1, write_timeout=0.5)
        except (SerialException, OSError) as exc:
            messagebox.showerror('串口打开失败', str(exc))
            return
        self.stop_event.clear()
        self.worker = SerialWorker(self.ser, self.rx_queue, self.stop_event)
        self.worker.start()
        self.connection_var.set(f'已连接 {port}')
        self.connect_btn.configure(text='断开')
        self.tip_var.set('已连接。建议点击“重新检测与归零”，并保持传感器无压力约 3 秒。')
        self._log(f'[LOCAL] connected {port} @ {BAUD}')
        self.after(300, self.query_status)

    def disconnect(self):
        self.stop_event.set()
        if self.ser:
            try:
                self.ser.close()
            except OSError:
                pass
        self.ser = None
        self.worker = None
        self.connection_var.set('未连接')
        self.connect_btn.configure(text='连接')
        self.tip_var.set('先连接采集板，再点击“重新检测与归零”。')
        self._log('[LOCAL] disconnected')

    def send_command(self, command):
        if not self.ser or not self.ser.is_open:
            messagebox.showwarning('未连接', '请先连接采集板串口。')
            return
        try:
            self.ser.write((command.strip() + '\r\n').encode('ascii'))
            self._log(f'>> {command.strip()}')
        except (SerialException, OSError) as exc:
            messagebox.showerror('发送失败', str(exc))

    def query_status(self):
        if self.ser and self.ser.is_open:
            self.send_command('STATUS?')
            self.after(180, lambda: self.send_command('SENSOR?'))

    def do_selftest(self):
        if messagebox.askokcancel('检测传感器', '确认压力传感器已经接在 DDS_v 与 Input_v 之间，并保持不按压。\n\n程序会保持同步参考运行，先静音 DDS 测底噪，再恢复 1 kHz DDS 测同频载波。'):
            self._set_sensor_state('检测中…')
            self.selftest_var.set('同步检测中…')
            self.tip_var.set('正在检测传感器，请保持传感器无压力且不要触碰。')
            self.send_command('SELFTEST')

    def do_reset_measurement(self):
        if messagebox.askokcancel('重新检测与归零', '该操作会清除当前零点和满量程标定，然后重新检测 DDS_v → 传感器 → Input_v 链路。\n\n请先接好传感器，并在接下来的约 4 秒内保持完全无压力。'):
            self.clear_plot()
            self._set_sensor_state('检测中…')
            self.pressure_var.set('等待重新标定')
            self.selftest_var.set('同步检测中…')
            self.tip_var.set('正在重新检测并自动归零，请勿按压或触碰传感器。')
            self.send_command('RESET')

    def do_zero(self):
        if messagebox.askokcancel('无压力归零', '保持传感器已连接且完全无压力，接下来约 2 秒不要触碰。'):
            self.tip_var.set('正在无压力归零，请保持传感器静止。')
            self.send_command('ZERO')

    def do_full(self):
        if messagebox.askokcancel('满量程标定', '先完成无压力归零。\n\n按下确定后，持续保持你定义的“满量程/参考压力”约 1.5 秒。'):
            self.tip_var.set('正在满量程标定，请持续保持参考压力。')
            self.send_command('FULL')

    def do_clear_cal(self):
        if messagebox.askyesno('清除标定', '确定清除零点与满量程标定吗？传感器检测结果会保留。'):
            self.send_command('CLEARCAL')
            self.pressure_var.set('未标定')
            self.zero_var.set('--')
            self.full_var.set('--')

    def toggle_record(self):
        if self.csv_file:
            self.stop_record()
            return
        default = f'project4_sync_{dt.datetime.now():%Y%m%d_%H%M%S}.csv'
        path = filedialog.asksaveasfilename(title='保存采集数据', defaultextension='.csv', initialfile=default, filetypes=[('CSV 文件', '*.csv')])
        if not path:
            return
        self.csv_path = Path(path)
        self.csv_file = open(self.csv_path, 'w', newline='', encoding='utf-8-sig')
        self.csv_writer = csv.writer(self.csv_file)
        self.csv_writer.writerow(['host_time', 'ms', 'adc_latest', 'adc_mean', 'adc_pp', 'adc_raw_rms', 'sync_carrier', 'zero', 'full', 'signed_delta', 'filtered_delta', 'pressure_percent', 'percent_valid', 'pulse_filtered', 'threshold', 'bpm', 'bpm_valid', 'quality', 'sensor_present', 'flags'])
        self.record_btn.configure(text='停止记录')
        self.record_var.set(self.csv_path.name)
        self._log(f'[LOCAL] recording -> {self.csv_path}')

    def stop_record(self):
        if self.csv_file:
            self.csv_file.flush()
            self.csv_file.close()
        self.csv_file = None
        self.csv_writer = None
        self.record_btn.configure(text='开始记录 CSV')
        self.record_var.set('未记录')
        self._log('[LOCAL] recording stopped')

    def clear_plot(self):
        self.start_ms = None
        for series in (self.times, self.carrier_values, self.zero_values, self.full_values, self.raw_delta, self.filtered_delta, self.pulse_values, self.threshold_values):
            series.clear()
        self._draw()

    def _poll(self):
        changed = False
        for _ in range(400):
            try:
                line = self.rx_queue.get_nowait()
            except queue.Empty:
                break
            if line.startswith('__SERIAL_ERROR__:'):
                self._log(line)
                self.disconnect()
                break
            self._log(line)
            changed |= self._parse_line(line)
        if changed:
            self._draw()
        self.after(50, self._poll)

    def _parse_line(self, line):
        if line.startswith('DATA,'):
            return self._parse_data(line)
        if line.startswith('P4_BOOT,'):
            data = self._parse_keyvals(line)
            self.fw_var.set(data.get('FW', self.fw_var.get()))
            self.tip_var.set('固件已启动。等待同步传感器自检和自动归零。')
        elif line.startswith('STATUS,'):
            data = self._parse_keyvals(line)
            self.fw_var.set(data.get('FW', self.fw_var.get()))
            self._apply_status(data)
        elif line.startswith('SENSOR,'):
            self._apply_status(self._parse_keyvals(line))
        elif line.startswith('SELFTEST,'):
            data = self._parse_keyvals(line)
            present = data.get('PRESENT', '0') == '1'
            off = data.get('OFF', '--')
            on = data.get('ON', '--')
            threshold = data.get('TH', '--')
            ratio_raw = data.get('RATIO', '0')
            try:
                ratio_text = f'{int(ratio_raw) / 1000:.2f}×'
            except ValueError:
                ratio_text = '--'
            self._set_sensor_state('已连接' if present else '未检测到')
            self.selftest_var.set(f'OFF {off} / ON {on} / 阈值 {threshold} / {ratio_text}')
            if present:
                self.tip_var.set('传感器链路已检测到，正在自动进行无压力归零。')
            else:
                self.tip_var.set('未检测到有效同频载波，请检查 DDS_v、传感器、Input_v 接线后重新检测。')
        elif line.startswith('CALDONE,ZERO='):
            self.zero_var.set(line.split('=', 1)[1])
            self.pressure_var.set('待满量程标定')
            self.tip_var.set('零点完成。可直接观察相对变化；需要 0–100% 时再做满量程标定。')
        elif line.startswith('CALDONE,FULL='):
            data = self._parse_keyvals(line)
            self.full_var.set(data.get('FULL', '--'))
            if data.get('VALID', '0') == '1':
                self.pressure_var.set('标定完成')
                self.tip_var.set('满量程标定完成，压力百分比已启用。')
            else:
                self.pressure_var.set('满量程变化太小')
                self.tip_var.set('满量程标定失败：参考压力与零点差值太小。')
                messagebox.showwarning('满量程标定失败', '满量程与零点差值太小，请增大施加压力后重新标定。')
        elif line.startswith('WARN,SELFTEST,SENSOR_NOT_PRESENT'):
            self._set_sensor_state('未检测到')
        elif line.startswith('ERR,ZERO,SENSOR_NOT_PRESENT'):
            messagebox.showwarning('无法归零', '尚未检测到压力传感器，请先点击“检测传感器”。')
        return False

    @staticmethod
    def _parse_keyvals(line):
        result = {}
        for item in line.split(',')[1:]:
            if '=' in item:
                key, value = item.split('=', 1)
                result[key] = value
        return result

    def _apply_status(self, data):
        if 'PRESENT' in data:
            self._set_sensor_state('已连接' if data['PRESENT'] == '1' else '未检测到')
        if 'CARRIER' in data:
            self.carrier_var.set(data['CARRIER'])
        if 'ZERO' in data:
            self.zero_var.set(data['ZERO'] if data['ZERO'] != '0' else '--')
        if 'FULL' in data:
            self.full_var.set(data['FULL'] if data['FULL'] != '0' else '--')
        if 'PCT' in data and data.get('PCTV', '0') == '1':
            self.pressure_var.set(f"{data['PCT']} %")
        if 'FILT' in data:
            self.delta_var.set(data['FILT'])
        if 'OFF' in data and 'ON' in data:
            ratio_raw = data.get('RATIO', '0')
            try:
                ratio_text = f'{int(ratio_raw) / 1000:.2f}×'
            except ValueError:
                ratio_text = '--'
            self.selftest_var.set(f"OFF {data['OFF']} / ON {data['ON']} / 阈值 {data.get('TH', '--')} / {ratio_text}")
        if 'SYNCI' in data or 'SYNCQ' in data or 'BINS' in data:
            self.sync_var.set(f"I {data.get('SYNCI', '--')} / Q {data.get('SYNCQ', '--')} / bins {data.get('BINS', '--')}")
        if 'RAW_RMS' in data:
            self.adc_var.set(f"宽带RMS {data['RAW_RMS']}")
        if 'FLAGS' in data:
            self.flags_var.set(data['FLAGS'])

    def _parse_data(self, line):
        parts = line.split(',')
        if len(parts) != 20:
            return False
        try:
            values = [int(v, 0) for v in parts[1:19]]
            flags = parts[19]
        except ValueError:
            return False
        ms, adc_latest, adc_mean, adc_pp, adc_rms, carrier, zero, full, signed_delta, filtered_delta, pressure_pct, percent_valid, pulse_filtered, threshold, bpm, bpm_valid, quality, sensor_present = values
        if self.start_ms is None:
            self.start_ms = ms
        t = (ms - self.start_ms) / 1000.0
        self.times.append(t)
        self.carrier_values.append(carrier)
        self.zero_values.append(float(zero) if zero else math.nan)
        self.full_values.append(float(full) if full else math.nan)
        self.raw_delta.append(signed_delta)
        self.filtered_delta.append(filtered_delta)
        self.pulse_values.append(pulse_filtered)
        self.threshold_values.append(threshold)
        self._set_sensor_state('已连接' if sensor_present else '未检测到')
        self.carrier_var.set(str(carrier))
        self.delta_var.set(str(filtered_delta))
        self.zero_var.set(str(zero) if zero else '--')
        self.full_var.set(str(full) if full else '--')
        self.pressure_var.set(f'{pressure_pct} %' if percent_valid else '相对变化可用' if zero else '未标定')
        self.bpm_var.set(str(bpm) if bpm_valid else '--')
        self.quality_var.set(f'{quality} %' if bpm_valid else '--')
        self.adc_var.set(f'mean {adc_mean} / pp {adc_pp} / 宽带RMS {adc_rms}')
        self.flags_var.set(flags)
        self.last_data = {'ms': ms, 'adc_latest': adc_latest, 'adc_mean': adc_mean, 'adc_pp': adc_pp, 'adc_rms': adc_rms, 'carrier': carrier, 'zero': zero, 'full': full, 'signed_delta': signed_delta, 'filtered_delta': filtered_delta, 'pressure_pct': pressure_pct, 'percent_valid': percent_valid, 'pulse_filtered': pulse_filtered, 'threshold': threshold, 'bpm': bpm, 'bpm_valid': bpm_valid, 'quality': quality, 'sensor_present': sensor_present, 'flags': flags}
        if self.csv_writer:
            self.csv_writer.writerow([dt.datetime.now().isoformat(timespec='milliseconds'), ms, adc_latest, adc_mean, adc_pp, adc_rms, carrier, zero, full, signed_delta, filtered_delta, pressure_pct, percent_valid, pulse_filtered, threshold, bpm, bpm_valid, quality, sensor_present, flags])
        return True

    def _draw(self):
        if not self.times:
            for line in (self.line_carrier, self.line_zero, self.line_full, self.line_raw, self.line_filtered, self.line_pulse, self.line_threshold):
                line.set_data([], [])
            self.carrier_title.set_text('1 kHz 同步 I/Q 解调载波｜等待数据')
            self.pressure_title.set_text('压力变化｜等待数据')
            self.pulse_title.set_text('脉搏检测｜BPM --')
            self.canvas.draw_idle()
            return
        xs = list(self.times)
        carrier = list(self.carrier_values)
        zero = list(self.zero_values)
        full = list(self.full_values)
        raw = list(self.raw_delta)
        filt = list(self.filtered_delta)
        pulse = list(self.pulse_values)
        thresh = list(self.threshold_values)
        self.line_carrier.set_data(xs, carrier)
        self.line_zero.set_data(xs, zero)
        self.line_full.set_data(xs, full)
        self.line_raw.set_data(xs, raw)
        self.line_filtered.set_data(xs, filt)
        self.line_pulse.set_data(xs, pulse)
        self.line_threshold.set_data(xs, thresh)
        right = xs[-1]
        left = max(0.0, right - WINDOW_SECONDS)
        xmax = max(WINDOW_SECONDS, right + 0.2)
        self.ax_carrier.set_xlim(left, xmax)
        self._set_robust_ylim(self.ax_carrier, carrier + zero + full, minimum_span=10.0)
        self._set_robust_ylim(self.ax_pressure, raw + filt, minimum_span=10.0)
        self._set_robust_ylim(self.ax_pulse, pulse + thresh, minimum_span=8.0)
        sensor = self.sensor_var.get()
        pressure = self.pressure_var.get()
        bpm = self.bpm_var.get()
        self.carrier_title.set_text(f'1 kHz 同步载波｜传感器：{sensor}｜幅值：{self.carrier_var.get()}')
        self.pressure_title.set_text(f'压力变化｜{pressure}｜滤波值：{self.delta_var.get()}')
        self.pulse_title.set_text(f'脉搏检测｜BPM {bpm}｜质量 {self.quality_var.get()}')
        self.canvas.draw_idle()

    @staticmethod
    def _set_robust_ylim(ax, values, minimum_span):
        finite = [float(v) for v in values if math.isfinite(float(v))]
        if not finite:
            ax.set_ylim(-minimum_span / 2, minimum_span / 2)
            return
        ordered = sorted(finite)
        n = len(ordered)
        lo = ordered[int((n - 1) * 0.02)]
        hi = ordered[int((n - 1) * 0.98)]
        if hi - lo < minimum_span:
            center = (hi + lo) / 2
            lo = center - minimum_span / 2
            hi = center + minimum_span / 2
        pad = max((hi - lo) * 0.15, 1.0)
        ax.set_ylim(lo - pad, hi + pad)

    def _log(self, text):
        stamp = dt.datetime.now().strftime('%H:%M:%S.%f')[:-3]
        self.log_text.insert('end', f'[{stamp}] {text}\n')
        self.log_text.see('end')
        if int(self.log_text.index('end-1c').split('.')[0]) > 5000:
            self.log_text.delete('1.0', '1000.0')

    def on_close(self):
        self.stop_record()
        self.disconnect()
        self.destroy()
if __name__ == '__main__':
    app = Project4Upper()
    app.mainloop()
