#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <pthread.h>
#include <arpa/inet.h>
#include <sys/socket.h>

#define PORT 8080
#define BUFFER_SIZE 5
#define MESSAGE_SIZE 256
#define LOG_SIZE 320
#define LOG_FILE "server.log"

typedef struct
{
    int fd;
    struct sockaddr_in addr;
} ClientInfo;

static char buffer[BUFFER_SIZE][LOG_SIZE];
static int count = 0;
/* The mutex protects both buffer and count. */
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t buffer_full = PTHREAD_COND_INITIALIZER;
static pthread_cond_t space_available = PTHREAD_COND_INITIALIZER;

static int receive_message(int fd, char message[MESSAGE_SIZE])
{
    size_t used = 0;
    char chunk[128];
    for (;;)
    {
        ssize_t n = recv(fd, chunk, sizeof chunk, 0);
        if (n < 0)
        {
            if (errno == EINTR)
                continue;
            perror("recv");
            return -1;
        }
        if (n == 0)
            break;
        if (used + (size_t)n >= MESSAGE_SIZE)
            return -1;
        for (ssize_t i = 0; i < n; i++)
            if (chunk[i] == '\n' || chunk[i] == '\r' || chunk[i] == '\0')
                return -1;
        memcpy(message + used, chunk, (size_t)n);
        used += (size_t)n;
    }
    message[used] = '\0';
    return used ? 0 : -1;
}

static int craft_log_message(char entry[LOG_SIZE], const ClientInfo *client,
                             const char *message)
{
    char ip[INET_ADDRSTRLEN];
    if (!inet_ntop(AF_INET, &client->addr.sin_addr, ip, sizeof ip))
        return -1;
    int n = snprintf(entry, LOG_SIZE, "[%s:%u] %s", ip,
                     (unsigned)ntohs(client->addr.sin_port), message);
    return n >= 0 && n < LOG_SIZE ? 0 : -1;
}

static void write_log_to_file(void)
{
    FILE *fp = fopen(LOG_FILE, "a");
    if (!fp)
    {
        perror("fopen");
        exit(EXIT_FAILURE);
    }
    for (int i = 0; i < count; i++)
    {
        if (fprintf(fp, "%s\n", buffer[i]) < 0)
        {
            perror("fprintf");
            fclose(fp);
            exit(EXIT_FAILURE);
        }
    }
    if (fclose(fp) == EOF)
    {
        perror("fclose");
        exit(EXIT_FAILURE);
    }
}

static void *handle_client(void *arg)
{
    ClientInfo *client = arg;
    char message[MESSAGE_SIZE], entry[LOG_SIZE];
    int ok = receive_message(client->fd, message) == 0 &&
             craft_log_message(entry, client, message) == 0;
    close(client->fd);
    free(client);
    if (!ok)
        return NULL;
    pthread_mutex_lock(&mutex);
    while (count == BUFFER_SIZE)
        pthread_cond_wait(&space_available, &mutex);
    strcpy(buffer[count], entry);
    count++;
    if (count == BUFFER_SIZE)
        pthread_cond_signal(&buffer_full);
    pthread_mutex_unlock(&mutex);
    return NULL;
}

static void *logger(void *arg)
{
    (void)arg;
    for (;;)
    {
        pthread_mutex_lock(&mutex);
        while (count < BUFFER_SIZE)
            pthread_cond_wait(&buffer_full, &mutex);
        write_log_to_file();
        count = 0;
        pthread_cond_broadcast(&space_available);
        pthread_mutex_unlock(&mutex);
    }
    return NULL;
}

int main(void)
{
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0)
    {
        perror("socket");
        return 1;
    }
    int reuse = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse) < 0)
    {
        perror("setsockopt");
        close(server_fd);
        return 1;
    }
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(server_fd, (struct sockaddr *)&addr, sizeof addr) < 0 ||
        listen(server_fd, 16) < 0)
    {
        perror("bind/listen");
        close(server_fd);
        return 1;
    }
    pthread_t logger_thread;
    int err = pthread_create(&logger_thread, NULL, logger, NULL);
    if (err != 0)
    {
        fprintf(stderr, "pthread_create (logger): %s\n", strerror(err));
        close(server_fd);
        return 1;
    }
    err = pthread_detach(logger_thread);
    if (err != 0)
    {
        fprintf(stderr, "pthread_detach (logger): %s\n", strerror(err));
        close(server_fd);
        return 1;
    }
    printf("Server listening on port %d\n", PORT);
    for (;;)
    {
        ClientInfo *client = malloc(sizeof *client);
        if (!client)
        {
            perror("malloc");
            close(server_fd);
            return 1;
        }
        socklen_t len = sizeof client->addr;
        client->fd = accept(server_fd, (struct sockaddr *)&client->addr, &len);
        if (client->fd < 0)
        {
            perror("accept");
            free(client);
            continue;
        }
        pthread_t worker;
        err = pthread_create(&worker, NULL, handle_client, client);
        if (err != 0)
        {
            fprintf(stderr, "pthread_create (worker): %s\n", strerror(err));
            close(client->fd);
            free(client);
            continue;
        }
        err = pthread_detach(worker);
        if (err != 0)
            fprintf(stderr, "pthread_detach (worker): %s\n", strerror(err));
    }
}