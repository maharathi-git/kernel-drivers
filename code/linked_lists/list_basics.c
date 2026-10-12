#include <stdio.h>
#include <stdlib.h>

typedef struct node {
	struct node *next;
	int data;
}Node;

// create node
Node *create_node(int val){
	Node *n = malloc(sizeof(Node));
	if (!n) {
		printf("malloc\n");
		return NULL;
	}
	n->data = val;
	n->next = NULL;
	return n;
}

// insert first
void insert_first(Node **head, int val) {
	Node *n = create_node(val);
	if (!n) {
		printf("insert_first\n");
		return;
	}
	n->next = *head;
	*head = n;
}

// insert last
void insert_last(Node **head, int val) {
	Node *n = create_node(val);
	if (!n) {
		printf("insert_last\n");
		return;
	}
	if (!(*head) || !head) {
		*head = n;
	} else {
		Node *t = *head;
		while (t->next)
			t = t->next;
		t->next = n;
	}
}

// delete node with pointer
void del_node(Node *n) {
	if ( !n || !n->next)
		return;
	Node *t = n->next;
	n->data = t->data;
	n->next = t->next;
   	free(t);
}

// delete nth node from end
void del_nend(Node **head, int n) {
	Node *s = *head,
		 *f = *head;
	while (n-- && f && f->next)
		f = f->next;

	while (f) {
		s = s->next;
		f = f->next;
	}
	del_node(s);
}

// reverse the linked list by flipping the links
void reverse_list(Node **head) {
	Node *curr = *head,
		 *prev = NULL,
		 *next = NULL;
	while (curr) {
		next = curr->next;
		curr->next = prev;
		prev = curr;
		curr = next;
	}
	*head = prev;
}

// reverse the linked list using recursion
Node *reverse_list_rec(Node **head) {
    if (!(*head) || !(*head)->next)
        return *head;

    Node *n = reverse_list_rec(&(*head)->next);
    (*head)->next->next = *head;
    (*head)->next = NULL;

    *head = n;
}

// find & remove loop in a list
void removeLoop(Node **head) {
    if (!*head || !(*head)->next)
    	return;

    Node *slow = *head,
    	 *fast = *head;

    while (fast && fast->next) { // Detect cycle
        slow = slow->next;
        fast = fast->next->next;
        if (slow == fast) {
        	printf("loop detect @ '%d'=='%d'\n", slow->data, fast->data);
        	break;
        }
    }
    if (slow != fast)
    	return; // no cycle

    slow = *head; // Find cycle start
    while (slow != fast) { // slow == fast == cycle start
        slow = slow->next;
        fast = fast->next;
    }

    // Find last node in loop and break it
    printf("loop starting @ '%d'\n", slow->data);
    Node *tail = slow;
    while (tail->next != slow)
        tail = tail->next;
    printf("loop ending @ '%d'\n", tail->data);
    tail->next = NULL;
}

void insert_loop(Node **head) {
	Node *t = *head;
	while (t->next)
		t = t->next;
	t->next = (*head)->next->next;
	printf("inserted loop @ '%d'\n", t->next->data);
}

void merge_lists(Node **l1, Node **l2) {
    Node *p = create_node(0);
    if (!p)
    	return;

    Node *n_p = p;
    while ((*l1) && (*l2)) {
        if ((*l1)->data <= (*l2)->data) {
        	p->next = *l1;
        	*l1 = (*l1)->next;
        } else {
        	p->next = *l2;
        	*l2 = (*l2)->next;
        }
        p = p->next;
    }
    p->next = *l1 ? *l1 : *l2; // attach remaining
    *l1 = n_p->next;
}

// free the list
void free_list(Node **head) {
	Node *temp = NULL;
	while (*head) {
		temp = *head;
		temp = temp->next;
		free(*head);
		*head = temp;
	}
	printf("freed list\n");
}

// print the list
void print_list(Node **head) {
	Node *temp = *head;
	while (temp) {
		printf("%d->", temp->data);
		temp = temp->next;
	}
	printf("NULL");
}

int main(void) {
	Node *list12 = NULL;

	for (int i =0; i<12; ++i)
		insert_first(&list12, (i*12));

	print_list(&list12);
	printf(": list12\n");

	printf("del 3rd node from list12\n");
	del_node(list12->next->next);
	print_list(&list12);

	printf("\n");
	reverse_list(&list12);
	print_list(&list12);
	printf(": reversed\n");

	reverse_list(&list12);
	print_list(&list12);
	printf(": reversed\n");

	del_nend(&list12, 5);
	print_list(&list12);
	printf(": deleted 5th node from end\n");

	Node *list13 = NULL;
	for (int i=0; i<13; ++i)
		insert_last(&list13, (i*13));

	print_list(&list13);
	printf(": list13\n");

	insert_loop(&list13);

	removeLoop(&list13);
	print_list(&list13);
	printf(": list13 after loop removal\n");

	reverse_list(&list12);
	merge_lists(&list12, &list13);
	print_list(&list12);
	printf(": merged\n");

	free_list(&list12);
	// free_list(&list13);
}