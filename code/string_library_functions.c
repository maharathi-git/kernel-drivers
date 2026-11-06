#include <stdio.h>

size_t my_strlen(const char *s)
{
	const char *p = s;
	while(*p++);
	return (p - s);
}

void my_strcpy(char *d, const char *s)
{
	while ((*d++ = *s++));
}

void my_strncpy(char *d, const char *s, size_t n)
{
	size_t i = 0;
	for (i=0; i<n && s[i]; i++)
		d[i] = s[i];
	for (i; i<=n; i++)
		d[i] = 0;
}

void my_strcat(char *d, const char *s)
{
	while (*d++);
	--d;
	while ((*d++ = *s++));
}

void my_strncat(char *d, const char *s, size_t n)
{
	while (*d++);
	--d;
	while (n-- && (*d++ = *s++));
	--d; ++n;
	while (n--) *d++ = 0;
}

int my_strcmp(const char *a, const char *b)
{
	while (*a && *b && *a++ == *b);
	return *(const unsigned char *)a - *(const unsigned char *)b;
}

int my_strncmp(const char *a, const char *b, size_t n)
{
	while (n-- && *a && *b && *a++ = *b++);
	return n? *(const unsigned char *)a - *(const unsigned char *)b: 0;
}

char *my_strchr(const char *s, int c)
{
	do {
		if (*s == (char)c)
			return (char *)s;
	} while(*s++);
	return NULL;
}

char *mystrrchr(const char *s, int c)
{
	const char *last = NULL;
	do {
		if (*s == (char)c)
			last = s;
	} while (*s++);
	return (char *)last;
}

char *my_strstr(const char *h, const char *n)
{
	if (!(*n))
		return (char *)h;
	for (; *h; h++) {
		const char *a = h, *b = n;
		while (*a && *b && *a++ == *b++);
		if (!(*b))
			return (char *)h;
	}
	return NULL;
}

int is_palindrome(const char *s) {
    const char *i = s, *j = s + strlen(s) - 1;
    while (i < j) if (*i++ != *j--) return 0;
    return 1;
}

void *my_memcpy(void *d, const void *s, size_t n) {       // undefined if regions overlap
    unsigned char *dp = d; const unsigned char *sp = s;
    while (n--) *dp++ = *sp++;
    return d;
}

void *my_memmove(void *d, const void *s, size_t n) {      // safe for overlap
    unsigned char *dp = d; const unsigned char *sp = s;
    if (dp < sp) { while (n--) *dp++ = *sp++; }           // copy forward
    else { dp += n; sp += n; while (n--) *--dp = *--sp; } // copy backward
    return d;
}

void *my_memset(void *p, int c, size_t n) {
    unsigned char *q = p;
    while (n--) *q++ = (unsigned char)c;
    return p;
}

int my_memcmp(const void *a, const void *b, size_t n) {
    const unsigned char *x = a, *y = b;
    for (; n; n--, x++, y++) if (*x != *y) return *x - *y;
    return 0;
}

void reverse_words(char *s) {
    if (!*s) return;
    rev(s, s + strlen(s) - 1);
    char *w = s;
    for (char *p = s; ; p++) {
        if (*p == ' ' || *p == '\0') {
            rev(w, p - 1);
            w = p + 1;
            if (!*p) break;
        }
    }
}

int is_anagram(const char *a, const char *b) {
    int cnt[256] = {0};
    while (*a) cnt[(unsigned char)*a++]++;
    while (*b) cnt[(unsigned char)*b++]--;
    for (int i = 0; i < 256; i++) if (cnt[i]) return 0;
    return 1;
}

int first_unique(const char *s) {
    int cnt[256] = {0};
    for (const char *p = s; *p; p++) cnt[(unsigned char)*p]++;
    for (int i = 0; s[i]; i++) if (cnt[(unsigned char)s[i]] == 1) return i;
    return -1;
}

void remove_dups_inplace(char *s) {
    unsigned char seen[256] = {0};
    char *w = s;
    for (; *s; s++)
        if (!seen[(unsigned char)*s]) { seen[(unsigned char)*s] = 1; *w++ = *s; }
    *w = '\0';
}

void remove_char(char *s, char c) {
    char *w = s;
    for (; *s; s++) if (*s != c) *w++ = *s;
    *w = '\0';
}

int is_rotation(const char *a, const char *b) {
    if (strlen(a) != strlen(b)) return 0;
    char *t = malloc(2 * strlen(a) + 1);
    strcpy(t, a); strcat(t, a);
    int r = strstr(t, b) != NULL;
    free(t);
    return r;
}

void compress(const char *s, char *out) {
    while (*s) {
        char c = *s; int n = 0;
        while (*s == c) { n++; s++; }
        out += sprintf(out, "%c%d", c, n);
    }
}

// Binary string of a number
void print_bin(unsigned n) { for (int i = 31; i >= 0; i--) putchar((n >> i) & 1 ? '1' : '0'); }
// Print a string without a loop
void print_rec(const char *s) { if (*s) { putchar(*s); print_rec(s + 1); } }
// strlen without a loop or a counter (recursion)
size_t len_rec(const char *s) { return *s ? 1 + len_rec(s + 1) : 0; }
int main(void)
{
	char *string = "himalayalu";

	printf("'%s' len=%lu\n", string, my_strlen(string));

	char d[32] = {0};
	my_strcpy(d, string);
	printf("'%s' is copy of '%s'\n", d, string);

	int LEN_CPY = 8;
	my_strncpy(d, string, LEN_CPY);
	printf("%d bytes of '%s' to %s\n", LEN_CPY, string, d);

	char *s2 = " parvathalu";
	printf("'%s' + ", d);
	my_strcat(d, s2);
	printf("'%s' = '%s'\n", s2, d);

	char *s3 = " hiranya varnam";
	printf("%d bytes of '%s' to '%s'", LEN_CPY, s3, d);
	my_strncat(d, s3, LEN_CPY);
	printf(" = '%s'\n", d);


	printf("end of main\n");
}