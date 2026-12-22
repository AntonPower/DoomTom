/* Kleine C-Bibliothek fuer den TomTom: nur, was Doom braucht (src/libc.c). */
#ifndef MINI_H
#define MINI_H
#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
#include <limits.h>
typedef struct mini_file FILE;
extern FILE *stdout, *stderr;
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define EOF (-1)
extern int errno;
#define EISDIR 21
void *memcpy(void *, const void *, size_t); void *memmove(void *, const void *, size_t);
void *memset(void *, int, size_t); int memcmp(const void *, const void *, size_t);
size_t strlen(const char *); char *strcpy(char *, const char *); char *strncpy(char *, const char *, size_t);
char *strcat(char *, const char *); int strcmp(const char *, const char *); int strncmp(const char *, const char *, size_t);
int strcasecmp(const char *, const char *); int strncasecmp(const char *, const char *, size_t);
char *strchr(const char *, int); char *strrchr(const char *, int); char *strstr(const char *, const char *); char *strdup(const char *);
void *malloc(size_t); void *calloc(size_t, size_t); void *realloc(void *, size_t); void free(void *);
int atoi(const char *); int abs(int); void exit(int) __attribute__((noreturn)); char *getenv(const char *); int system(const char *);
int printf(const char *, ...); int fprintf(FILE *, const char *, ...); int vfprintf(FILE *, const char *, va_list);
int snprintf(char *, size_t, const char *, ...); int vsnprintf(char *, size_t, const char *, va_list); int sscanf(const char *, const char *, ...);
int puts(const char *); int putchar(int); int fflush(FILE *);
FILE *fopen(const char *, const char *); int fclose(FILE *); size_t fread(void *, size_t, size_t, FILE *); size_t fwrite(const void *, size_t, size_t, FILE *);
int fseek(FILE *, long, int); long ftell(FILE *); int remove(const char *); int rename(const char *, const char *); int mkdir(const char *, int);
static inline int toupper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static inline int tolower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static inline int isspace(int c) { return c == ' ' || (c >= 9 && c <= 13); }
static inline int isprint(int c) { return c >= 32 && c < 127; }
#endif
