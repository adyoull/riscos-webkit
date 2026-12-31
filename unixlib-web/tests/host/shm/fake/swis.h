#define _IN(i)     (1U << (i))
#define _INR(i,j)  ((~0U << (i)) ^ (~0U << ((j) + 1)))
#define _OUT(i)    (1U << (31 - (i)))
#define _OUTR(i,j) (~0U >> (i) ^ ~0U >> ((j) + 1))
#define OS_DynamicArea 1
#define OS_Memory 2
#define OS_Module 3
#define OS_SynchroniseCodeAreas 4
#define OS_ReadMonotonicTime 5
extern void *_swix (int, unsigned, ...);
