#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile sig_atomic_t was_sighup = 0;

static void sighup_handler(int signal_number) {
    (void)signal_number;
    was_sighup = 1;
}

static bool parse_port(int argc, char *argv[], int *out_port) {
    *out_port = 5000;
    if (argc > 2) {
        fprintf(stderr, "Использование: %s [port]\n", argv[0]);
        return false;
    }
    if (argc < 2) {
        return true;  
    }

    errno = 0;
    char *end = NULL;
    long value = strtol(argv[1], &end, 10);

    if (errno != 0 || end == argv[1] || *end != '\0') {
        fprintf(stderr, "Ошибка: '%s' не целое число\n", argv[1]);
        return false;
    }
    if (value < 1 || value > 65535) {
        fprintf(stderr, "Ошибка: порт должен быть в диапазоне от 1 до 65535\n");
        return false;
    }
    *out_port = (int)value;
    return true;
}

int main(int argc, char *argv[]) {
    int port = 0;
    if (!parse_port(argc, argv, &port)) {
        return EXIT_FAILURE;
    }

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    int yes = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) == -1) {
        perror("setsockopt");
        close(server_fd);
        return EXIT_FAILURE;
    }

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons((uint16_t)port);
    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) == -1) {
        perror("bind");
        close(server_fd);
        return EXIT_FAILURE;
    }

    if (listen(server_fd, 16) == -1) {
        perror("listen");
        close(server_fd);
        return EXIT_FAILURE;
    }

    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = sighup_handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    if (sigaction(SIGHUP, &action, NULL) == -1) {
        perror("sigaction");
        close(server_fd);
        return EXIT_FAILURE;
    }

    sigset_t blocked_mask, original_mask;
    sigemptyset(&blocked_mask);
    sigaddset(&blocked_mask, SIGHUP);
    if (sigprocmask(SIG_BLOCK, &blocked_mask, &original_mask) == -1) {
        perror("sigprocmask");
        close(server_fd);
        return EXIT_FAILURE;
    }

    printf("[server] порт %d, PID = %d\n", port, getpid());
    fflush(stdout);

    int client_fd = -1;
    int received_total = 0;
    int running = 1;

    while (running) {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(server_fd, &read_fds);
        int max_fd = server_fd;
        if (client_fd != -1) {
            FD_SET(client_fd, &read_fds);
            if (client_fd > max_fd) {
                max_fd = client_fd;
            }    
        }

        int ready = pselect(max_fd + 1, &read_fds, NULL, NULL, NULL, &original_mask);

        if (ready == -1) {
            if (errno == EINTR) {
            } else {
                perror("pselect"); 
                break;
            }
        }

        if (was_sighup) {
            was_sighup = 0;
            printf("[server] получен SIGHUP, продолжаем работу\n");
            fflush(stdout);
        }

        if (ready <= 0) 
            continue;

        if (FD_ISSET(server_fd, &read_fds)) {
            int new_fd = accept(server_fd, NULL, NULL);
            
            if (new_fd == -1) {
                if (errno != EINTR && errno != EAGAIN){
                    perror("accept");
                } 
            }   else if (client_fd == -1) {
                    client_fd = new_fd;
                    printf("[server] принято (fd=%d), оставляем\n", new_fd);
                    fflush(stdout);
            }   else {
                    printf("[server] ещё одно (fd=%d), закрываем\n", new_fd);
                    fflush(stdout);
                    close(new_fd);
            }
        }

        if (client_fd != -1 && FD_ISSET(client_fd, &read_fds)) {
            char buffer[4096];
            ssize_t received = recv(client_fd, buffer, sizeof(buffer), 0);
            if (received > 0) {
                received_total += (int)received;
                printf("[server] получено %zd байт (всего %d)\n", received, received_total);
                fflush(stdout);
            } else if (received == 0) {
                printf("[server] клиент закрыл (fd=%d)\n", client_fd);
                fflush(stdout);
                close(client_fd);
                client_fd = -1;
            } else {
                if (errno != EINTR) { 
                    perror("recv"); 
                    close(client_fd); 
                    client_fd = -1; 
                }
            }
        }
    }

    if (client_fd != -1) {
        close(client_fd);
    }
    
    close(server_fd);
    sigprocmask(SIG_SETMASK, &original_mask, NULL);
    
    return EXIT_SUCCESS;

}