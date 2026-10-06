#include <stdio.h>
#include <pthread.h>

#define MAX 30
int count = 0;

pthread_mutex_t mutex;
pthread_cond_t cond;

void *even(void *) {
	while (count < MAX) {
		pthread_mutex_lock(&mutex);
		while(count%2)
			pthread_cond_wait(&cond, &mutex);
		if (count < MAX)
			printf("Even: %d\n", count++);
		pthread_cond_signal(&cond);
		pthread_mutex_unlock(&mutex);
	}
	return NULL;
}

void *odd(void *) {
	while (count < MAX) {
		pthread_mutex_lock(&mutex);
		while(!(count%2))
			pthread_cond_wait(&cond, &mutex);
		if (count < MAX)
			printf("odd: %d\n", count++);
		pthread_cond_signal(&cond);
		pthread_mutex_unlock(&mutex);
	}
	return NULL;
}

int main(void) {
	pthread_t t1, t2;

	pthread_mutex_init(&mutex, NULL);
	pthread_cond_init(&cond, NULL);

	pthread_create(&t1, NULL, even, NULL);
	pthread_create(&t2, NULL, odd, NULL);

	pthread_join(t1, NULL);
	pthread_join(t2, NULL);

	return 0;
}