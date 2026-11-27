#!/usr/bin/env python3
import argparse
import csv
import datetime as dt
from collections import deque

import matplotlib.pyplot as plt
from matplotlib.animation import FuncAnimation
import serial


def parse_args():
    parser = argparse.ArgumentParser(description="Project 4 DDS_v/Input_v sensor monitor")
    parser.add_argument("--port", required=True, help="Board COM port, e.g. COM12")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--window", type=int, default=600)
    return parser.parse_args()


def main():
    args = parse_args()
    ser = serial.Serial(args.port, args.baud, timeout=0.02)

    xs = deque(maxlen=args.window)
    pressure = deque(maxlen=args.window)
    pulse = deque(maxlen=args.window)
    rms_values = deque(maxlen=args.window)
    start_ms = None
    last = {
        "bpm": 0,
        "valid": 0,
        "quality": 0,
        "pressure_pct": 0,
        "rms": 0,
        "flags": "0x0000",
    }

    filename = "sensor_" + dt.datetime.now().strftime("%Y%m%d_%H%M%S") + ".csv"
    csv_file = open(filename, "w", newline="", encoding="utf-8-sig")
    writer = csv.writer(csv_file)
    writer.writerow([
        "ms", "adc_latest", "adc_mean", "adc_pp", "adc_rms",
        "signed_delta", "pressure_filtered", "pressure_percent",
        "pulse_filtered", "threshold", "bpm", "valid", "quality", "flags"
    ])

    fig, ax = plt.subplots()
    line_pressure, = ax.plot([], [], label="relative pressure")
    line_pulse, = ax.plot([], [], label="pulse filtered")
    ax.set_xlabel("time (s)")
    ax.set_ylabel("relative signal")
    ax.legend()
    ax.set_title("Waiting for DATA...")

    def update(_frame):
        nonlocal start_ms

        while ser.in_waiting:
            text = ser.readline().decode("ascii", errors="ignore").strip()
            if not text:
                break
            print(text)
            if not text.startswith("DATA,"):
                continue

            parts = text.split(",")

            # V2 format:
            # DATA,ms,latest,mean,pp,rms,signed,pressure,pct,pulse,threshold,bpm,valid,quality,flags
            if len(parts) == 15:
                try:
                    values = [int(value, 0) for value in parts[1:14]]
                    flags = parts[14]
                except ValueError:
                    continue

                (ms, adc_latest, adc_mean, adc_pp, adc_rms, signed_delta,
                 pressure_filtered, pressure_pct, pulse_filtered, threshold,
                 bpm, valid, quality) = values

                if start_ms is None:
                    start_ms = ms
                xs.append((ms - start_ms) / 1000.0)
                pressure.append(pressure_filtered)
                pulse.append(pulse_filtered)
                rms_values.append(adc_rms)
                last.update(
                    bpm=bpm,
                    valid=valid,
                    quality=quality,
                    pressure_pct=pressure_pct,
                    rms=adc_rms,
                    flags=flags,
                )
                writer.writerow([
                    ms, adc_latest, adc_mean, adc_pp, adc_rms, signed_delta,
                    pressure_filtered, pressure_pct, pulse_filtered, threshold,
                    bpm, valid, quality, flags
                ])

            # Backward compatibility with V1 format.
            elif len(parts) == 14:
                try:
                    values = [int(value, 0) for value in parts[1:13]]
                    flags = parts[13]
                except ValueError:
                    continue

                ms, raw, amplitude, signal, filtered, threshold, bpm, valid, quality, mn, mx, mean = values
                if start_ms is None:
                    start_ms = ms
                xs.append((ms - start_ms) / 1000.0)
                pressure.append(amplitude)
                pulse.append(filtered)
                rms_values.append(0)
                last.update(
                    bpm=bpm,
                    valid=valid,
                    quality=quality,
                    pressure_pct=0,
                    rms=0,
                    flags=flags,
                )

        if xs:
            line_pressure.set_data(xs, pressure)
            line_pulse.set_data(xs, pulse)
            ax.relim()
            ax.autoscale_view()
            bpm_text = str(last["bpm"]) if last["valid"] else "--"
            ax.set_title(
                f"Pressure {last['pressure_pct']}% | RMS {last['rms']} | "
                f"BPM {bpm_text} | quality {last['quality']}% | {last['flags']}"
            )
        return line_pressure, line_pulse

    animation = FuncAnimation(fig, update, interval=50, blit=False, cache_frame_data=False)
    try:
        plt.show()
    finally:
        csv_file.flush()
        csv_file.close()
        ser.close()
        print("Saved:", filename)


if __name__ == "__main__":
    main()
