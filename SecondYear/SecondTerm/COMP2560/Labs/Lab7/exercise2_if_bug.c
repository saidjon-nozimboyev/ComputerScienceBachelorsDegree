#include <stdio.h>
#include <pthread.h>
#include <unistd.h>

int buffer[1] = {42};
int count = 0;
pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t not_empty = PTHREAD_COND_INITIALIZER;

void *consumer(void *arg) {
    long id = (long)arg;
    pthread_mutex_lock(&mutex);
    printf("Consumer %ld: checking buffer\n", id);
    while (count == 0) { /* recheck the shared condition after every wakeup */
        pthread_cond_wait(&not_empty, &mutex);
    }
    if (count == 0) {
        printf("Consumer %ld: ERROR - woke with empty buffer\n", id);
        /* Diagnostic guard avoids an invalid removal during the lab */
        pthread_mutex_unlock(&mutex);
        return NULL;
    }
    count--;
    printf("Consumer %ld: removed %d\n", id, buffer[0]);
    pthread_mutex_unlock(&mutex);
    return NULL;
}

int main(void) {
    pthread_t a, b;
    pthread_create(&a, NULL, consumer, (void *)1L);
    pthread_create(&b, NULL, consumer, (void *)2L);
    sleep(1); /* teaching aid: allow both consumers to wait */
    pthread_mutex_lock(&mutex);
    count = 1;
    pthread_cond_broadcast(&not_empty); /* wake both for one item */
    pthread_mutex_unlock(&mutex);
    pthread_join(a, NULL);
    pthread_join(b, NULL);
    return 0;
}
