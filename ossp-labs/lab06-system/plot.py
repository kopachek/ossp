# Обработка результатов: таблица, два графика, проверка журнала
# Использование: python plot.py results.csv hook.log
import sys
import pandas as pd
import matplotlib.pyplot as plt

csv_path = sys.argv[1] if len(sys.argv) > 1 else "results.csv"
log_path = sys.argv[2] if len(sys.argv) > 2 else "hook.log"

df = pd.read_csv(csv_path)

# 1. корректность подсчета
print("Корректность подсчета (custom_hook == wndproc == count):")
print(df[["count", "run", "custom_hook", "wndproc", "stopped", "ok"]].to_string(index=False))
print("Все запуски корректны:", bool(df["ok"].all()))

# 2. таблица результатов (время обработки, мс)
names = {20: "А (20)", 100: "Б (100)", 500: "В (500)"}
rows = []
for n, g in df.groupby("count"):
    t = list(g.sort_values("run")["total_ms"])
    row = {"Конфигурация": names.get(n, str(n))}
    for i, v in enumerate(t, 1):
        row["Запуск %d, мс" % i] = round(v, 3)
    row["Среднее, мс"] = round(sum(t) / len(t), 3)
    rows.append(row)
table = pd.DataFrame(rows)
print("\nТаблица результатов:")
print(table.to_string(index=False))
table.to_csv("table.csv", index=False, encoding="utf-8-sig")

# 3. профильные показатели
prof = df.groupby("count").agg(
    custom=("custom_hook", "mean"),
    wndproc=("wndproc", "mean"),
    total_hook=("total_hook", "mean"),
    span_ms=("hook_span_ms", "mean"),
    total_ms=("total_ms", "mean"),
).round(3)
prof["мкс/сообщ."] = (prof["span_ms"] * 1000 / prof.index).round(1)
print("\nПрофильные показатели (средние):")
print(prof.to_string())
prof.to_csv("profile.csv", encoding="utf-8-sig")

# 4. график 1: время от числа сообщений
mean = df.groupby("count")["total_ms"].mean()
mn = df.groupby("count")["total_ms"].min()
mx = df.groupby("count")["total_ms"].max()
plt.figure(figsize=(7, 4.5))
plt.errorbar(mean.index, mean.values, yerr=[mean - mn, mx - mean], marker="o", capsize=4)
plt.title("Время обработки PostMessage-сообщений с активным WH_GETMESSAGE")
plt.xlabel("Количество сообщений WM_TEST, шт.")
plt.ylabel("Время обработки, мс")
plt.grid(True)
plt.tight_layout()
plt.savefig("graph1_time.png", dpi=150)

# 5. график 2: распределение сообщений по категориям
cats = df.groupby("count")[["custom_hook", "timer", "mouse", "keyboard", "paint", "other"]].mean()
cats.columns = ["custom", "timer", "mouse", "keyboard", "paint", "other"]
ax = cats.plot(kind="bar", stacked=True, figsize=(7, 4.5))
ax.set_title("Распределение перехваченных сообщений по категориям")
ax.set_xlabel("Количество отправленных WM_TEST, шт.")
ax.set_ylabel("Число перехваченных сообщений, шт.")
ax.grid(True, axis="y")
plt.xticks(rotation=0)
plt.tight_layout()
plt.savefig("graph2_categories.png", dpi=150)

# 6. проверка журнала: после HOOK_REMOVE нет HOOK_MSG
active = False
bad = 0
removes = 0
with open(log_path, encoding="utf-8-sig") as f:
    for line in f:
        if "HOOK_INSTALL" in line:
            active = True
        elif "HOOK_REMOVE" in line:
            active = False
            removes += 1
        elif "HOOK_MSG" in line and not active:
            bad += 1
print("\nПроверка журнала: снятий хука = %d, записей HOOK_MSG после снятия = %d -> %s"
      % (removes, bad, "OK" if bad == 0 else "ОШИБКА"))
print("Сохранено: table.csv, profile.csv, graph1_time.png, graph2_categories.png")
