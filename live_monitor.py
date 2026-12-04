
import csv
import serial
import matplotlib
matplotlib.use("QtAgg")
import matplotlib.pyplot as plt
from collections import deque

PORT = "COM10"
BAUD_RATE = 115200
LOG_FILE = "pressure_log.csv"
MAX_POINTS = 20
MAX_PRESSURE_MMHG = 300.0

timestamps = deque(maxlen=MAX_POINTS)
adc_values = deque(maxlen=MAX_POINTS)
pressure_values = deque(maxlen=MAX_POINTS)

def save_latest_values():
    with open(LOG_FILE, "w", newline="") as file:
        writer = csv.writer(file)
        writer.writerow(["timestamp", "adc", "pressure_mmhg"])
        for timestamp, adc, pressure in zip(
            timestamps, adc_values, pressure_values
        ):
            writer.writerow([timestamp, adc, f"{pressure:.2f}"])

def main():
    print("Connecting to PulseGuard on", PORT)

    try:
        ser = serial.Serial(PORT, BAUD_RATE, timeout=1)
    except serial.SerialException as error:
        print("Could not open serial port:", error)
        return

    print("Connected. Waiting for ESP32 readings...")
    print("Press Ctrl+C to stop.")

    plt.ion()
    fig, ax = plt.subplots()
    line, = ax.plot([], [], marker="o")
    ax.set_title("PulseGuard - Latest 20 Pressure Readings")
    ax.set_xlabel("Latest samples")
    ax.set_ylabel("Pressure (mmHg)")
    ax.set_ylim(0, MAX_PRESSURE_MMHG)
    ax.grid(True)

    last_displayed = None

    try:
        while True:
            raw_line = ser.readline().decode(
                "utf-8", errors="ignore"
            ).strip()

            if not raw_line.startswith("CSV,"):
                continue

            fields = raw_line.split(",")

            if len(fields) < 4:
                continue

            try:
                timestamp_ms = int(fields[1])
                adc = int(fields[2])
            except ValueError:
                continue

            if not 0 <= adc <= 4095:
                continue

            # Convert ADC to the assumed 0-300 mmHg range.
            pressure = (adc / 4095.0) * MAX_PRESSURE_MMHG

            timestamps.append(timestamp_ms)
            adc_values.append(adc)
            pressure_values.append(pressure)

            save_latest_values()

            if adc != last_displayed:
                print(
                    f"Pressure: {pressure:.2f} mmHg "
                    f"(ADC: {adc})"
                )
                last_displayed = adc

            line.set_data(
                range(len(pressure_values)),
                list(pressure_values)
            )

            ax.set_xlim(0, max(MAX_POINTS - 1, len(pressure_values) - 1))
            fig.canvas.draw_idle()
            fig.canvas.flush_events()
            plt.pause(0.01)

    except KeyboardInterrupt:
        print("\nLive monitor stopped.")

    finally:
        ser.close()
        plt.ioff()
        plt.close(fig)

if __name__ == "__main__":
    main()
