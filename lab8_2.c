/*
 * Лабораторна робота №8, завдання 2.
 * Багатопотокова програма (pthread): 3 робочі потоки з параметрами,
 * 4-й потік з нескінченним циклом, який скасовується з головного потоку.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>

/* Індивідуальні дані для кожного робочого потоку */
typedef struct {
    int  id;
    char text[64];
} thread_data_t;

/* Робочий потік: друкує свої дані й коректно завершується */
static void *worker(void *arg) {
    thread_data_t *d = (thread_data_t *)arg;
    printf("[Потік %d] Отримано рядок: \"%s\"\n", d->id, d->text);
    pthread_exit((void *)(long)d->id);       /* код завершення = ID потоку */
}

/* 4-й потік: нескінченний цикл із випадковою затримкою (1-3 с) */
static void *infinite_worker(void *arg) {
    (void)arg;
    unsigned int seed = (unsigned int)pthread_self();
    int n = 0;
    for (;;) {
        unsigned int delay = rand_r(&seed) % 3 + 1;
        printf("[Потік 4] Ітерація %d, затримка %u с...\n", ++n, delay);
        fflush(stdout);
        sleep(delay);        /* sleep() - точка скасування (cancellation point) */
    }
    return NULL;             /* недосяжний код */
}

int main(void) {
    pthread_t workers[3], inf;
    thread_data_t data[3] = {
        {1, "Привіт від першого потоку"},
        {2, "Другий потік на зв'язку"},
        {3, "Третій потік завершує роботу"}
    };

    /* 1. Створюємо 3 робочі потоки з індивідуальними параметрами */
    for (int i = 0; i < 3; i++) {
        if (pthread_create(&workers[i], NULL, worker, &data[i]) != 0) {
            perror("pthread_create (worker)");
            return EXIT_FAILURE;
        }
    }

    /* 2. Створюємо 4-й потік із нескінченним циклом */
    if (pthread_create(&inf, NULL, infinite_worker, NULL) != 0) {
        perror("pthread_create (infinite)");
        return EXIT_FAILURE;
    }

    /* 3. Пауза в головному потоці, повідомлення і скасування 4-го потоку */
    sleep(4);
    printf("[Головний потік] Час вийшов, скасовую 4-й потік.\n");
    pthread_cancel(inf);

    /* 4. Приєднуємо потоки */
    for (int i = 0; i < 3; i++) {
        void *ret;
        pthread_join(workers[i], &ret);
        printf("[Головний потік] Потік %d завершився, код = %ld\n",
               i + 1, (long)ret);
    }

    void *status;
    pthread_join(inf, &status);
    if (status == PTHREAD_CANCELED)
        printf("[Головний потік] Потік 4: статус == PTHREAD_CANCELED (так, потік скасовано).\n");
    else
        printf("[Головний потік] Потік 4: статус != PTHREAD_CANCELED.\n");

    return EXIT_SUCCESS;
}