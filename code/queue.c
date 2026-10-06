#include <stdio.h>
#include <stdlib.h>

#define MAX 10

typedef struct queue {
	int arr[MAX];
	int front;
	int rear;
	int count;
}queue;

void init_queue(queue *q) {
	q->front = 0;
	q->rear = 0;
	q->count = 0;
}

int is_empty(queue *q) {
	return q->count == 0;
}

int is_full(queue *q) {
	return q->count == MAX;
}

int enqueue(queue *q, int *val) {
	if (is_full(q)) {
		printf("queue full\n");
		return -1;
	}
	q->arr[q->rear] = (*val)*12;
	q->rear = (q->rear +1) %MAX;
	q->count++;
	return 0;
}

int dequeue(queue *q, int *val) {
	if (is_empty(q)) {
		printf("queue empty\n");
		return -1;
	}
	*val = q->arr[q->front];
	q->front = (q->front +1) %MAX;
	q->count--;
	return 0;
}

void view_queue(queue *q) {
	for (int i=0; i < q->count; ++i)
		printf("%d ", q->arr[(q->front +i) %MAX]);
}
int main(void)
{
	queue *q = malloc(sizeof(queue));
	if (!q) {
		printf("malloc\n");
		return -1;
	}

	view_queue(q);
	for (int i=0; i < MAX +2; ++i) {
		if (enqueue(q, &i))
			printf("enqueue failed @ count %d\n", q->count);
	}

	view_queue(q);
	for (int i=0, j=0; i < MAX +2; ++i) {
		if (dequeue(q, &j)) {
			printf("enqueue failed @ count %d\n", q->count);
			continue;
		}
		printf("%d ", j);
	}
	view_queue(q);

	free(q);
	return 0;
}