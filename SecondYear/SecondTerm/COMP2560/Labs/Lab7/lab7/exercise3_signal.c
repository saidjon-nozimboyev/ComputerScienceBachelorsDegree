#include <stdio.h>
#include <pthread.h>
#include <unistd.h>

int ready = 0;
pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t cond = PTHREAD_COND_INITIALIZER;

void *consumer(void *arg) {
    (void)arg;
    pthread_mutex_lock(&mutex);
    while (!ready) {
        printf("Consumer: waiting for data\n");
        pthread_cond_wait(&cond, &mutex);
    }
    printf("Consumer: data is ready\n");
    pthread_mutex_unlock(&mutex);
    return NULL;
}

void *producer(void *arg) {
    (void)arg;
    pthread_mutex_lock(&mutex);
    ready = 1;
    printf("Producer: ready = 1\n");
    pthread_mutex_unlock(&mutex);
    pthread_cond_signal(&cond);
    return NULL;
}

int main(void) {
    pthread_t p, c;
    pthread_create(&c, NULL, consumer, NULL);
    pthread_create(&p, NULL, producer, NULL);
    pthread_join(p, NULL);
    pthread_join(c, NULL);
    pthread_cond_destroy(&cond);
    pthread_mutex_destroy(&mutex);
    return 0;
}
