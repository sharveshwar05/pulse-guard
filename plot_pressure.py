
import csv
import sys
import matplotlib.pyplot as plt


def main():
    if len(sys.argv) != 2:
        print("Usage: python plot_pressure.py pressure_log.csv")
        return

    times = []
    readings = []

    with open(sys.argv[1], newline="") as file:
        reader = csv.DictReader(file)

        for row in reader:
            times.append(float(row["time_seconds"]))
            readings.append(int(row["adc_value"]))

    if not readings:
        print("No pressure readings found.")
        return

    plt.plot(times, readings)
    plt.xlabel("Time (seconds)")
    plt.ylabel("ADC reading (0-4095)")
    plt.title("PulseGuard Pressure Reading")
    plt.grid(True)
    plt.tight_layout()
    plt.savefig("pressure_plot.png", dpi=150)
    print("Graph saved as pressure_plot.png")


if __name__ == "__main__":
    main()

