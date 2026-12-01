/*
 * Лабораторна робота №8, завдання 3.
 * Задача про філософів, що обідають (5 потоків, 5 м'ютексів-виделок).
 *
 * Нумерація (як у прикладі з умови): філософи 1..5, виделки 1..5.
 *   ліва виделка філософа i  = i-1 (для філософа 1 це виделка 5),
 *   права виделка філософа i = i.
 *
 * Параметри запуску:
 *   -m N   кількість порцій лапші на філософа        (за замовч. 5)
 *   -t MS  таймаут очікування двох виделок, мс       (за замовч. 5000)
 *   -d MS  пауза між взяттям першої і другої виделки (за замовч. 100)
 *   -o     упорядкований режим: спочатку виделка з меншим номером
 *          (усуває взаємне блокування). Без -o: спочатку ліва, потім права.
 *   -s N   початкове значення генератора випадкових чисел
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <stdarg.h>
#include <pthread.h>

#define N 5

/* Інтервали випадкових часів, мс */
#define THINK_MIN 100
#define THINK_MAX 500
#define EAT_MIN   100
#define EAT_MAX   500

static pthread_mutex_t forks[N];       /* виделки */
static int fork_busy[N];               /* 1 - зайнята (Х), 0 - вільна (О) */
static int fork_owner[N];              /* ID філософа, що тримає виделку (0 - ніхто) */
static int deadlock_seen = 0;          /* чи зафіксовано взаємне блокування */
static pthread_mutex_t log_mutex = PTHREAD_MUTEX_INITIALIZER;

static int meals_total = 5;
static int timeout_ms  = 5000;
static int hold_ms     = 100;
static int ordered     = 0;
static unsigned int base_seed = 0;

static int slept[N];                   /* 1 - філософ "заснув" (таймаут) */

typedef struct {
    int id;                            /* 1..N */
    unsigned int seed;
} philosopher_t;

/* ---------- допоміжні функції ---------- */

static void sleep_ms(int ms) {
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

static int rand_range(unsigned int *seed, int lo, int hi) {
    return lo + (int)(rand_r(seed) % (unsigned)(hi - lo + 1));
}

/* Мітка часу HH:MM:SS.mmm */
static void timestamp(char *buf, size_t len) {
    struct timespec ts;
    struct tm tm;
    clock_gettime(CLOCK_REALTIME, &ts);
    localtime_r(&ts.tv_sec, &tm);
    snprintf(buf, len, "%02d:%02d:%02d.%03ld",
             tm.tm_hour, tm.tm_min, tm.tm_sec, ts.tv_nsec / 1000000L);
}

/*
 * Потокобезпечний вивід події. Якщо change_fork > 0, у тому ж критичному
 * розділі (під log_mutex) змінюємо стан виделки й друкуємо вектор стану,
 * тому вектор завжди відповідає порядку рядків у журналі.
 * show_state: чи друкувати рядок "Стан виделок".
 */
static void log_event(int change_fork, int who, int busy, int show_state,
                      const char *fmt, ...) __attribute__((format(printf, 5, 6)));

static void log_event(int change_fork, int who, int busy, int show_state,
                      const char *fmt, ...) {
    char ts[16], msg[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);

    pthread_mutex_lock(&log_mutex);
    if (change_fork > 0) {
        fork_busy[change_fork - 1]  = busy;
        fork_owner[change_fork - 1] = busy ? who : 0;
    }
    timestamp(ts, sizeof ts);
    printf("%s %s\n", ts, msg);
    if (show_state) {
        printf("Стан виделок ");
        for (int i = 0; i < N; i++)
            printf("%s", fork_busy[i] ? "Х" : "О");   /* кирилічні Х / О */
        printf("\n");
    }
    /* Взаємне блокування: усі виделки зайняті, і кожен філософ тримає рівно одну
     * (тобто ніхто не має двох виделок і не може почати їсти). */
    if (change_fork > 0 && busy && !deadlock_seen) {
        int cnt[N + 1] = {0}, all_busy = 1, one_each = 1;
        for (int i = 0; i < N; i++) {
            if (!fork_busy[i]) all_busy = 0;
            else cnt[fork_owner[i]]++;
        }
        for (int id = 1; id <= N; id++)
            if (cnt[id] != 1) one_each = 0;
        if (all_busy && one_each) {
            deadlock_seen = 1;
            printf("%s !!! ВЗАЄМНЕ БЛОКУВАННЯ: кожен філософ тримає по одній виделці "
                   "і чекає на сусідню.\n", ts);
        }
    }
    fflush(stdout);
    pthread_mutex_unlock(&log_mutex);
}

/* Спроба захопити виделку f (1..N) до дедлайну. 0 - успіх, -1 - таймаут. */
static int take_fork(int id, int f, const char *side,
                     const struct timespec *deadline) {
    pthread_mutex_t *m = &forks[f - 1];
    int rc = pthread_mutex_trylock(m);
    if (rc == EBUSY) {
        log_event(0, 0, 0, 0, "Філософ %d не зміг узяти виделку %d (%s).",
                  id, f, side);
        rc = pthread_mutex_timedlock(m, deadline);   /* чекаємо, поки звільниться */
    }
    if (rc != 0)
        return -1;
    log_event(f, id, 1, 1, "Філософ %d узяв виделку %d (%s).", id, f, side);
    return 0;
}

static void put_fork(int id, int f, const char *side) {
    pthread_mutex_unlock(&forks[f - 1]);
    log_event(f, id, 0, 1, "Філософ %d поклав виделку %d (%s).", id, f, side);
}

/* ---------- потік філософа ---------- */

static void *philosopher(void *arg) {
    philosopher_t *p = (philosopher_t *)arg;
    int id = p->id;
    int left  = (id == 1) ? N : id - 1;
    int right = id;

    /* Порядок захоплення: за замовчуванням ліва -> права.
     * У режимі -o першою береться виделка з меншим номером. */
    int first = left, second = right;
    const char *first_side = "ліву", *second_side = "праву";
    if (ordered && right < left) {
        first = right;  second = left;
        first_side = "праву"; second_side = "ліву";
    }

    for (int meal = 1; meal <= meals_total; meal++) {
        /* --- Думає --- */
        log_event(0, 0, 0, 0, "Філософ %d думає.", id);
        sleep_ms(rand_range(&p->seed, THINK_MIN, THINK_MAX));

        /* --- Намагається взяти обидві виделки (спільний дедлайн) --- */
        struct timespec deadline;
        clock_gettime(CLOCK_REALTIME, &deadline);
        deadline.tv_sec  += timeout_ms / 1000;
        deadline.tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
        if (deadline.tv_nsec >= 1000000000L) {
            deadline.tv_sec++;
            deadline.tv_nsec -= 1000000000L;
        }

        if (take_fork(id, first, first_side, &deadline) != 0)
            goto sleep_now;

        sleep_ms(hold_ms);        /* пауза між першою і другою виделкою */

        if (take_fork(id, second, second_side, &deadline) != 0) {
            put_fork(id, first, first_side);      /* не тримаємо виделку, засинаючи */
            goto sleep_now;
        }

        /* --- Їсть --- */
        log_event(0, 0, 0, 0, "Філософ %d почав їсти (порція %d з %d).",
                  id, meal, meals_total);
        sleep_ms(rand_range(&p->seed, EAT_MIN, EAT_MAX));
        log_event(0, 0, 0, 0, "Філософ %d закінчив їсти.", id);

        /* Звільняє обидві виделки: спочатку ліву, потім праву */
        put_fork(id, left, "ліву");
        put_fork(id, right, "праву");
    }
    log_event(0, 0, 0, 0, "Філософ %d наївся (лапша закінчилась), потік завершено.", id);
    return NULL;

sleep_now:
    slept[id - 1] = 1;
    log_event(0, 0, 0, 0,
              "Філософ %d не дочекався виделок за %d мс і заснув (потік завершується).",
              id, timeout_ms);
    return NULL;
}

/* ---------- main ---------- */

int main(int argc, char **argv) {
    base_seed = (unsigned int)time(NULL);
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-m") && i + 1 < argc)      meals_total = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-t") && i + 1 < argc) timeout_ms  = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-d") && i + 1 < argc) hold_ms     = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) base_seed   = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "-o"))                 ordered     = 1;
        else {
            fprintf(stderr, "Використання: %s [-m порцій] [-t таймаут_мс] [-d пауза_мс] [-s seed] [-o]\n",
                    argv[0]);
            return EXIT_FAILURE;
        }
    }

    printf("Режим: %s; порцій: %d; таймаут: %d мс; пауза між виделками: %d мс\n",
           ordered ? "упорядкований (без взаємного блокування)"
                   : "ліва -> права (можливий deadlock)",
           meals_total, timeout_ms, hold_ms);

    for (int i = 0; i < N; i++)
        pthread_mutex_init(&forks[i], NULL);

    pthread_t th[N];
    philosopher_t ph[N];
    for (int i = 0; i < N; i++) {
        ph[i].id = i + 1;
        ph[i].seed = base_seed + (unsigned)i * 7919u;
        pthread_create(&th[i], NULL, philosopher, &ph[i]);
    }
    for (int i = 0; i < N; i++)
        pthread_join(th[i], NULL);

    int asleep = 0;
    for (int i = 0; i < N; i++) asleep += slept[i];
    printf("\n=== Підсумок ===\n");
    if (deadlock_seen)
        printf("Взаємне блокування СПОСТЕРІГАЛОСЯ (усі 5 виделок зайняті, ніхто не їсть).\n");
    else
        printf("Взаємного блокування не спостерігалося.\n");
    printf("Філософів, що заснули через таймаут: %d з %d.\n", asleep, N);

    for (int i = 0; i < N; i++)
        pthread_mutex_destroy(&forks[i]);
    return EXIT_SUCCESS;
}