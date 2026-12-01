/*
 * Лабораторна робота №8, завдання 1.
 * Симуляція конвеєра командного рядка:  ls -l | grep .c
 *
 * Схема:
 *   [дочірній 1: ls -l] --stdout--> (pipe) --stdin--> [дочірній 2: grep .c]
 *   Батьківський процес закриває свої копії кінців каналу і чекає на обох.
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

int main(void) {
    int fd[2];                       /* fd[0] - читання, fd[1] - запис */

    if (pipe(fd) == -1) {
        perror("pipe");
        return EXIT_FAILURE;
    }

    /* ---- Перший дочірній процес: ls -l ---- */
    pid_t pid1 = fork();
    if (pid1 == -1) {
        perror("fork (1)");
        return EXIT_FAILURE;
    }
    if (pid1 == 0) {
        close(fd[0]);                        /* читати з каналу не будемо */
        if (dup2(fd[1], STDOUT_FILENO) == -1) { /* stdout -> кінець запису */
            perror("dup2 (1)");
            _exit(EXIT_FAILURE);
        }
        close(fd[1]);                        /* оригінал вже не потрібен */
        execlp("ls", "ls", "-l", (char *)NULL);
        perror("execlp ls");                 /* сюди дійдемо лише при помилці */
        _exit(EXIT_FAILURE);
    }

    /* ---- Другий дочірній процес: grep .c ---- */
    pid_t pid2 = fork();
    if (pid2 == -1) {
        perror("fork (2)");
        return EXIT_FAILURE;
    }
    if (pid2 == 0) {
        close(fd[1]);                        /* писати в канал не будемо */
        if (dup2(fd[0], STDIN_FILENO) == -1) {  /* stdin <- кінець читання */
            perror("dup2 (2)");
            _exit(EXIT_FAILURE);
        }
        close(fd[0]);
        execlp("grep", "grep", ".c", (char *)NULL);
        perror("execlp grep");
        _exit(EXIT_FAILURE);
    }

    /* ---- Батьківський процес ----
     * Обов'язково закриваємо ОБИДВА кінці каналу, інакше grep ніколи
     * не отримає EOF (бо ще існує відкритий дескриптор запису) і зависне. */
    close(fd[0]);
    close(fd[1]);

    int status1, status2;
    waitpid(pid1, &status1, 0);
    waitpid(pid2, &status2, 0);

    printf("[Батьківський процес]: Конвеєр (PID %d | PID %d) успішно виконано.\n",
           (int)pid1, (int)pid2);
    return EXIT_SUCCESS;
}
