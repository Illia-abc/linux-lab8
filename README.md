# Лабораторна робота №8
Робота з процесами в Linux. Канали. Багатопотоковість. Синхронізація.

- `lab8_1.c` — конвеєр `ls -l | grep .c` через pipe/fork/dup2/exec
- `lab8_2.c` — pthread: 3 робочі потоки, 4-й скасовується через pthread_cancel
- `lab8_3.c` — задача про філософів, що обідають (м'ютекси)

## Збірка
gcc -Wall -pthread -o lab8_1 lab8_1.c
gcc -Wall -pthread -o lab8_2 lab8_2.c
gcc -Wall -pthread -o lab8_3 lab8_3.c

## Запуск філософів
./lab8_3 -m 3 -t 3000 -d 300 -s 1      # ліва -> права (буде deadlock)
./lab8_3 -m 3 -t 3000 -d 300 -s 1 -o   # з упорядкуванням (без deadlock)
