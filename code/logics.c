`
struct Node* reverseList(struct Node *head) {
    struct Node *curr = head,
                *prev = NULL,
                *next = NULL;
    while (curr) {
        next = curr->next;
        curr->next = prev;
        prev = curr;
        curr = next;
    }
    return prev;
}

struct Node* reverseList_rec(struct Node *head) {
    if (!head || !head->next)
        return head;
    struct Node *n = reverseList_rec(head->next);
    head->next->next = head;
    head->next = NULL;
    head = n;
}

int hasCycle(struct Node *head) {
    struct Node *slow = head,
         *fast = head;
    while (fast && fast->next) {
        slow = slow->next;
        fast = fast->next->next;
        if (slow == fast)
            return 1;
    }
    return 0;
}

void removeCycle(struct Node *head) {
    struct Node *s = head,
                *f = head;
    while (f && f->next) {
        s = s->next;
        f = f->next->next;
        if (s == f)
            break;
    }
    if (s!=f)
        return;
    s = head;
    while (s != f) {
        s = s->next;
        f = f->next;
    }
    struct Node *tail = s;
    while (tail->next != s)
        tail = tail->next;
    tail->next = NULL;
}


int nthFromEnd(struct Node *head, int n) {
    struct Node *slow = head,
                *fast = head;
    int nn = n;
    while (nn-- && fast && fast->next)
        fast = fast->next;
    nn = n;
    while(fast) {
        slow = slow->next;
        fast = fast->next;
        --nn;
    }
    return (slow && !nn)? slow->data: -1;
}

void reverseString(char *str) {
    char *i = str, *j = str+strlen(str) -1;
    while (i<j) {
        char t = *i;
        *i++ = *j;
        *j-- = t;
    }
}

void reverseWords(char *str) {
    for (; *str; *str++) {
        char *i = str, *j = strstr(str, " ");
        if (!j)
            j = strchr(str, 0);
        str = j--;
        while (i<j) {
            char t = *i;
            *i++ = *j;
            *j-- = t;
        }
    }
}

int isPalindrome(char *str) {
    char *i = str, *j = str +strlen(str) -1;
    while (i<j) {
        if (*i++ != *j--)
            return 0;
    }
    return 1;
}

int countSetBits(int n) {
    int c = 0;
    while(n) {
        n &= n-1;
        ++c;
    }
    return c;
}

int isPowerOf2(int n) {
    return n && !(n & (n -1));
}

void swap(int *a, int *b) {
    *a = *a^*b;
    *b = *a^*b;
    *a = *a^*b;
}

int findUnique(int arr[], int n) {
    int res =0;
    for (int i=0; i<n; ++i) {
        res ^= arr[i];
    }
    return res;
}

int removeDuplicates(char *str) {
    int read=1, write = 1;
    for (;str[read]!=0; read++) {
        if (str[read] != str[read-1])
            str[write++] = str[read];
    }
    str[write] = 0;
    return write;
}

unsigned int reverseBits(unsigned int n) {
    unsigned int res = 0;
    for (int i = 0; i < 32; i++) {
        res = (res << 1) | (n & 1);
        n >>= 1;
    }
    return res;
}

unsigned int rotateLeft(unsigned int n, int k) {
    k %= 32;
    if (!k) return n;
    return (n << k) | (n >> (32 - k));
    return 0;
}

unsigned int rotateRight(unsigned int n, int k) {
    k %= 32;
    if (!k) return n;
    return (n >> k) | (n << (32 - k));
    return 0;
}

x |=  (1u << n);     // set
x &= ~(1u << n);     // clear
x ^=  (1u << n);     // toggle
(x >> n) & 1         // test
x & (x-1)            // clears the lowest set bit → count set bits: while(x){x&=x-1;c++;}
(x & (x-1)) == 0     // power of 2 (x != 0)
x & -x               // isolate the lowest set bit

`