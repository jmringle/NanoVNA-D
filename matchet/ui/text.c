#include "text.h"

void put(char **p, char *end, const char *s) {
  while (*s && *p < end - 1) *(*p)++ = *s++;
  **p = 0;
}

void put_uint(char **p, char *end, uint32_t v, int digits) {
  char tmp[11];  // 4294967295: ten digits
  int n = 0;
  do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while ((v || n < digits) && n < (int)sizeof tmp);
  while (n && *p < end - 1) *(*p)++ = tmp[--n];
  **p = 0;
}
