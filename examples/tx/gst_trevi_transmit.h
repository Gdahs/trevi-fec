#include <gst/gst.h>
#include <gst/app/gstappsink.h>
#include <semaphore.h>      // 信号量操作相关头文件

#define OK      1
#define ERROR   0

typedef int Status;

/* 队列的结构 */
typedef struct QueueNode {
    unsigned char* buffer;
    unsigned int size;
    struct QueueNode* next;
}QueueNode;

/* 头指针结构，指向栈的头结点 */
typedef struct {
    QueueNode* front;
    QueueNode* rear;
    sem_t queue_mutex;  // 信号量，用于保护队列操作，使得在任何时候，只有一个线程能够执行队列的插入和弹出操作
}Queue;

/* 查看是否为空队列 */
Status QueueEmpty(Queue* Q);

/* 队列的初始化 */
Status InitQueue(Queue* Q);

/* 队列增加元素 */
Status InsertQueue(Queue* Q, unsigned char* buffer, unsigned int size);

/* 队列弹出结点 */
Status PopQueue(Queue* Q, unsigned char* buffer, unsigned int* size);

void * gst_main(void *arg);
