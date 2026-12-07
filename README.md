# V11 / Westwood+: сборка C++, эксперимент, один график

Пользовательских Python-обёрток запуска и сборки больше нет. CMake собирает ns-3 и стенд компилятором C++. Затем непосредственно запускается полученный исполняемый файл. Python используется отдельной командой только для рисунка.

Четыре панели раньше появились из-за `plt.subplots(2, 2)` в моём построителе. Сейчас сохранён один график: полезная скорость приёмника (goodput) от времени. Он показывает объём полезных данных, получаемый приложением за единицу времени. Остальные измерения остаются в CSV и не рисуются. Усреднения, сглаживания, проверки, автоматического анализа и сравнений в Python-коде нет.

## Среда

Команды ниже выполняются в Linux/WSL, в терминале Bash, из корня распакованного `westwood-v11`. Это не команды PowerShell. Нужны CMake, GCC/G++ >= 10.1, make, pkg-config и Python 3 для инфраструктуры ns-3 и построения рисунка. В Ubuntu/Debian зависимости можно установить так:

```bash
sudo apt update
sudo apt install build-essential cmake pkg-config python3 python3-matplotlib
```

В среде подготовки архива Linux/WSL не установлен и CMake недоступен. Поэтому здесь не заявляется успешная Linux-сборка. Изменённый C++ entry point собран доступным Windows GCC; автоматическое создание CSV-каталога и построение одного рисунка выполнены на нём. Linux-команды основаны на CMake-файлах этой версии проекта.

## 1. Настроить сборку ns-3

```bash
cmake -S . -B cmake-cache-linux \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ \
  -DNS3_EXAMPLES=OFF -DNS3_TESTS=OFF \
  -DNS3_PYTHON_BINDINGS=OFF -DNS3_WARNINGS_AS_ERRORS=OFF \
  -DNS3_SQLITE=OFF -DNS3_GSL=OFF \
  -DNS3_ENABLED_MODULES='core;network;stats;bridge;traffic-control;internet;point-to-point;applications'
```

## 2. Собрать стенд и необходимые библиотеки ns-3

```bash
cmake --build cmake-cache-linux --target scratch_test-stand_test-stand --parallel 4
```

Имя цели получается из `scratch/CMakeLists.txt`. При указанном профиле Release и VERSION=3.43 исполняемый файл называется:

```text
build/scratch/test-stand/ns3.43-test-stand
```

Старая папка с Windows-объектами и старый CMake-кэш не нужны. В исходниках удалена добавленная ранее обязательная линковка libpcap в корневом CMakeLists: в выбранной V11 сценарий PCAP E не подключён, для UDP-фона A-D эта зависимость не требуется. Папка `examples` включена в архив, поскольку корневой CMake всегда посещает её CMakeLists, даже при отключённых примерах.

## 3. Запустить C++-эксперимент

Без фонового шума:

```bash
./build/scratch/test-stand/ns3.43-test-stand \
  --tcpAlgo=WestwoodPlusCustom --dur=30 \
  --rate=10Mbps --delay=10ms --pkt=1000 --tick=20 \
  --noise=None
```

С постоянным шумом 3 Мбит/с:

```bash
./build/scratch/test-stand/ns3.43-test-stand \
  --tcpAlgo=WestwoodPlusCustom --dur=30 \
  --rate=10Mbps --delay=10ms --pkt=1000 --tick=20 \
  --noise=A --A=3
```

| Параметр | Смысл |
|---|---|
| --tcpAlgo | WestwoodPlusCustom, WestwoodPlus, NewReno или Cubic |
| --dur | Длительность моделирования, секунды |
| --rate | Ёмкость канала |
| --delay | Задержка канала в одну сторону |
| --pkt | MSS, байты |
| --tick | Период записи данных, миллисекунды; не период работы алгоритма TCP |
| --noise=None | Выключить фон |
| --noise=A --A=3 | Постоянный фон, 3 Мбит/с |
| --noise=B --B=6 --Bstart=2 | Ступенчатый фон |
| --noise=C --C1=2 --C2=6 --Cper=0.5 | Периодический фон |
| --noise=D --Dnp=30 --Dint=0.01 --Dseed=17 | Пуассоновский фон |
| --seed=11 --run=3 | Случайность ns-3 |
| --delAck=2 --sack=1 | Настройки ACK и SACK |
| --outputDir=data | Корневой каталог для исходных CSV |

Запускайте исполняемый файл из корня проекта. Он сам создаёт новую папку:

```text
data/WestwoodPlusCustom/<дата_и_время>/
```

В неё записываются `experiment_data.csv` с числовыми измерениями и `experiment_metadata.csv` с характеристиками опыта. Имя алгоритма, время запуска, длительность, канал, шум и другие параметры сохраняет сам C++-код. Дополнительные файлы фонового источника, если он включён, также попадают в эту папку.

В данных находятся `time_s`, `cwnd_bytes`, `ssthresh_bytes`, `bytes_in_flight`, `rtt_s`, `estimated_bandwidth_bps`, `received_bytes`, `goodput_bps`. Goodput записывается как 8 * приращение received_bytes / прошедшее время. Все скорости в CSV — бит/с, время — секунды, размеры — байты. Файл содержит измерения выбранного соединения, а не сопоставление нескольких алгоритмов.

После окончания программа печатает пути к CSV и готовую команду Python для этого опыта. Название метода для рисунка берётся из метаданных, а не задаётся повторно вручную.

## 4. Отдельно построить один рисунок

Matplotlib установлен командой из раздела «Среда». Построить рисунок, подставив напечатанную программой временную отметку:

```bash
python3 plot_experiments.py 'data/WestwoodPlusCustom/<дата_и_время>'
```

Скрипт читает два CSV и рисует одну линию goodput. Для оси Y бит/с переводятся в Мбит/с. Предел времени берётся из `duration_s`. Результат:

```text
results/WestwoodPlusCustom/<дата_и_время>.png
```

Заново построенный тот же опыт заменяет его PNG. Новый опыт получает другую временную отметку. Кратковременные всплески прикладного goodput возможны при выдаче ранее накопленных TCP-данных приложению; график не является измерением физической скорости линии.

## Знакомый интерфейс ./ns3

Вместо прямых CMake-команд можно использовать штатный интерфейс ns-3:

```bash
chmod +x ns3
./ns3 configure --build-profile=release --disable-examples --disable-tests \
  --enable-modules='core;network;stats;bridge;traffic-control;internet;point-to-point;applications'
./ns3 build scratch_test-stand_test-stand
./ns3 run 'scratch/test-stand/test-stand --tcpAlgo=WestwoodPlusCustom --dur=30 --noise=None'
```

`./ns3` — штатная служебная программа самого симулятора, написанная на Python. Собственная обёртка `run_experiments.py` удалена. Если нужен запуск без этого штатного интерфейса, используйте прямые CMake-команды и C++-файл из пунктов 1–3.
