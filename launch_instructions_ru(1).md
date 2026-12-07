# Инструкция по запуску проекта с алгоритмами управления перегрузкой/ ns-3 V11

Все команды выполняются в терминале Linux (Ubuntu) или Ubuntu в WSL, из корня проекта. 

## 1. Настроить сборку

Выполните один раз после распаковки:

```bash
chmod +x ns3

./ns3 configure --build-profile=release --disable-examples --disable-tests \
  --enable-modules='core;network;stats;bridge;traffic-control;internet;point-to-point;applications'
```

## 2. Собрать проект

```bash
./ns3 build scratch/test-stand/test-stand
```

При успешной сборке получается исполняемый файл:

```text
build/scratch/test-stand/ns3.43-test-stand
```

Если изменили исходные файлы .cc или .h, повторите команду сборки.

## 3. Этапы проведения экспериметов

Из корня проекта:

```bash
./build/scratch/test-stand/ns3.43-test-stand \
  --tcpAlgo=WestwoodPlusCustom \
  --dur=30 \
  --rate=10Mbps \
  --delay=10ms \
  --pkt=1000 \
  --tick=20 \
  --noise=None
```

Программа сама создаёт папку с названием алгоритма и временной отметкой запуска.

## 4. Какие параметры можно менять

| Параметр | Значение и единицы |
|---|---|
| --tcpAlgo=WestwoodPlusCustom | Собственная реализация Westwood+ |
| --tcpAlgo=WestwoodPlus | Штатная реализация ns-3 для сравнения |
| --tcpAlgo=NewReno | TCP NewReno |
| --tcpAlgo=Cubic | TCP Cubic |
| --dur=30 | Длительность моделирования, секунды |
| --rate=10Mbps | Пропускная способность канала, здесь 10 Мбит/с |
| --delay=10ms | Задержка канала в одну сторону |
| --pkt=1000 | MSS, байты |
| --tick=20 | Период записи измерений, миллисекунды |
| --noise=None | Выключить фоновый шум |
| --seed=11 --run=3 | Параметры случайности ns-3 |
| --delAck=2 | Настройка количества сегментов для delayed ACK |
| --sack=1 | Включить SACK; 0 — выключить |
| --outputDir=data | Корневой каталог исходных результатов |


## 5. Куда попадают результаты каждого эксперимента

При стандартном --outputDir=data:

```text
westwood-v11/
  data/
    WestwoodPlusCustom/
      <дата_и_время_запуска>/
        experiment_data.csv
        experiment_metadata.csv
    WestwoodPlus/
      <дата_и_время_запуска>/
        ...
    NewReno/
      <дата_и_время_запуска>/
        ...
  results/
    WestwoodPlusCustom/
      <дата_и_время_запуска>.png
    WestwoodPlus/
      <дата_и_время_запуска>.png
    NewReno/
      <дата_и_время_запуска>.png
```

Каждый запуск создаёт новую папку. Все сценарии одного алгоритма сохраняются внутри папки этого алгоритма.

experiment_data.csv — числовые измерения.

experiment_metadata.csv — характеристики опыта.
График TCP строится по двум experiment_*.csv.

## 6. Построить график

После эксперимента скопируйте напечатанную программой команду. Общий вид:

```bash
python3 plot_experiments.py 'data/WestwoodPlusCustom/<дата_и_время_запуска>'
```

Программа рисует график: полезная скорость приёмника (Мбит/с) от времени (с).
График сохраняется относительно папки самого скрипта:

```text
results/<название_алгоритма>/<дата_и_время_запуска>.png
```

