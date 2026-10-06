#include <stdio.h>
#include <stdlib.h>

#define MAX 10

typedef struct stack {
	int arr[MAX];
	int top;
}stack;

void init_stack(stack *s) {
	s->top = -1;
}

int is_empty(stack *s) {
	return s->top == -1;
}

int is_full(stack *s) {
	return s->top == MAX-1;
}

int push(stack *s, int *val) {
	if (is_full(s)) {
		printf("stack overflow\n");
		return 1;
	}
	s->arr[++s->top] = (*val)*13;
	return 0;
}

int pop(stack *s, int *val) {
	if (is_empty(s)) {
		printf("stack underflow\n");
		return 1;
	}
	*val = s->arr[s->top--];
	return 0;
}

int peek(stack *s, int *val) {
	if (is_empty(s)) {
		printf("stack empty\n");
		return 1;
	}
	*val = s->arr[s->top];
	return 0;
}

void view_stack(stack *s) {
	if (is_empty(s)) {
		printf("stac empty\n");
	}
}

int main(void) {
	stack *s = malloc(sizeof(stack));
	if (!s) {
		printf("malloc\n");
		return 1;
	}

	view_stack(s);

	for (int i=0; i < MAX +2; ++i) {
		if (push(s, &i))
			printf("push->%d\n", s->top);
	}
	view_stack(s);
	for (int i=0, j=0; i < MAX +2; ++i) {
		if (pop(s, &j))
			printf("pop->%d\n", s->top);
		printf("%d ", j);
	}
	printf("\n");

	free(s);
	return 0;
}