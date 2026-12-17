# Таблицы и графики по results.csv
# Установка: pip install matplotlib
# Запуск:    python plot.py [STUDENT_ID]
import csv
import sys
import matplotlib.pyplot as plt

SIZES, COUNTS = (64, 1000), (100, 500)

with open("results.csv", newline="") as f:
    rows = list(csv.DictReader(f))
if len(sys.argv) > 1:
    rows = [r for r in rows if r["id"] == sys.argv[1]]

data = {}
for size in SIZES:
    for count in COUNTS:
        # берутся три последних запуска каждой конфигурации
        runs = [r for r in rows if int(r["size"]) == size and int(r["count"]) == count][-3:]
        if len(runs) < 3:
            sys.exit(f"Нужно 3 запуска для size={size}, count={count}, найдено {len(runs)}")
        data[size, count] = runs


def values(key, column):
    return [float(r[column]) for r in data[key]]


def mean(key, column):
    return sum(values(key, column)) / 3


print("Таблица 1: полное время, мс (запуск 1, 2, 3, среднее)")
for key in data:
    t = values(key, "total_ms")
    print(f"{key[0]} Б x {key[1]}: " + " | ".join(f"{x:.2f}" for x in t),
          f"| {mean(key, 'total_ms'):.2f}")

print("\nТаблица 2: суммы за три запуска")
for key in data:
    total = {c: int(sum(values(key, c))) for c in
             ("sent", "received", "matched", "timeouts", "errors", "bytes_sent", "bytes_received")}
    print(f"{key[0]} Б x {key[1]}:", total,
          f"RTT={mean(key, 'rtt_avg_ms'):.4f} мс, {mean(key, 'kbps'):.0f} Кбит/с")


def plot(column, title, ylabel, filename):
    plt.figure()
    for size in SIZES:
        plt.plot(COUNTS, [mean((size, c), column) for c in COUNTS], marker="o", label=f"{size} байт")
    plt.title(title)
    plt.xlabel("Количество отправок, шт.")
    plt.ylabel(ylabel)
    plt.xticks(COUNTS)
    plt.ylim(bottom=0)
    plt.grid(True)
    plt.legend()
    plt.savefig(filename, dpi=150, bbox_inches="tight")


plot("rtt_avg_ms", "Средний RTT", "RTT, мс", "rtt.png")
plot("total_ms", "Полное время запуска", "Время, мс", "total_time.png")
print("\nСохранены rtt.png и total_time.png")
