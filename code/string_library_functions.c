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