#include <stddef.h>
void *memcpy(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
void *Osal_MemCpy(void *d, const void *s, unsigned int n) { return memcpy(d, s, n); }
void *Osal_MemSet(void *p, int v, unsigned int n) { return memset(p, v, n); }
int Osal_MemCmp(const void *a, const void *b, unsigned int n)
{
    const unsigned char *x = a, *y = b;
    for (unsigned int i = 0; i < n; i++) if (x[i] != y[i]) return x[i] - y[i];
    return 0;
}
