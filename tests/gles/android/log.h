#include <cstdio>
#define ANDROID_LOG_ERROR 1
#define ANDROID_LOG_INFO 2
#define __android_log_print(n,t,...) do { fprintf(stderr,__VA_ARGS__); fputc(10,stderr); } while (0)
