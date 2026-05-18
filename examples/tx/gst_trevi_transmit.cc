#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "gst_trevi_transmit.h"

/* 查看是否为空队列 */
Status QueueEmpty(Queue* Q) {
	Status ret;

	sem_wait(&Q->queue_mutex);
	ret = (Q->front == Q->rear ? TRUE : FALSE);
	sem_post(&Q->queue_mutex);

	return ret;
}

/* 队列的初始化 */
Status InitQueue(Queue* Q) {
	QueueNode* q = (QueueNode*)malloc(sizeof(QueueNode));	// 创建一个头结点
	q->next = NULL;
	Q->front = q;
	Q->rear = q;
	// sem_init()第二个参数设定为0，代表只有当前进程的线程能使用这个信号量；信号量初值(第三个参数)设定为1，表示在任何时刻只有一个线程可以访问资源
	if (sem_init(&Q->queue_mutex, 0, 1) < 0) {
		printf("Semaphore Initialization failed\n");
		return FALSE;
	}
	return OK;
}

/* 队列增加元素 */
Status InsertQueue(Queue* Q, unsigned char* buffer, unsigned int size) {
	QueueNode* q = (QueueNode*)malloc(sizeof(QueueNode));	// 创建一个新的结点，并分配空间
	// 如果分配成功，则继续
	if (q) {
		q->buffer = (unsigned char*)malloc(size);	// 以数据的大小来申请空间，不能以固定空间来申请，若数据量大于固定空间，则会产生数据丢失
		if (q->buffer) {
			/* 等待信号量 */
			sem_wait(&Q->queue_mutex);

			/* 插入操作 */
			memcpy(q->buffer, buffer, size);		// 复制内容给新加入结点的buffer指针指向的空间
			q->size = size;
			q->next = Q->rear->next;
			Q->rear->next = q;
			Q->rear = q;

			/* 释放信号量 */
			sem_post(&Q->queue_mutex);
			return OK;
		}
		else {
			printf("Allocate Buffer failed\n");
			return ERROR;
		}
	}
	else {
		printf("Allocate QueueNode failed\n");
		return ERROR;
	}
}

/* 队列弹出结点 */
Status PopQueue(Queue* Q, unsigned char* buffer, unsigned int* size) {
	/* 等待信号量 */
	sem_wait(&Q->queue_mutex);

	/* 弹出队列操作 */
	QueueNode* q;
	q = Q->front->next;		// 此时q为要弹出的结点
	if (q == Q->rear) {
		Q->front->next = q->next;
		Q->rear = Q->front;
	}
	else {
		Q->front->next = q->next;
	}
	// 将弹出的结点接收
	memcpy(buffer, q->buffer, q->size);
	*size = q->size;
	free(q->buffer);	// 先释放q->buffer所指向的空间，否则会造成内存泄漏
	free(q);

	/* 释放信号量 */
	sem_post(&Q->queue_mutex);
	return OK;
}


static GstFlowReturn new_sample_cb(GstAppSink* appsink, Queue* QStream) {
	GstSample *sample = NULL;
    GstBuffer *buffer = NULL;
    GstMapInfo map;

	// 阻塞获取样本
	sample = gst_app_sink_pull_sample(appsink);
    if (sample) {
        // 获取样本中的 GstBuffer
        buffer = gst_sample_get_buffer(sample);
		if (buffer) {
			// 映射 GstBuffer 以访问数据
        	gst_buffer_map(buffer, &map, GST_MAP_READ);

			// 处理数据
			InsertQueue(QStream, (unsigned char*)map.data, map.size);
		}
        // 取消映射
        gst_buffer_unmap(buffer, &map);

        // 释放样本
        gst_sample_unref(sample);
	}
	return GST_FLOW_OK;
}

/* gst-launch-1.0 v4l2src device=/dev/video0 ! videoconvert 
 * ! x264enc bitrate=3000 tune=zerolatency ! rtph264pay pt=96 mtu=512 ! appsink */

/* Element: pipeline, v4l2src, videoconvert, x264enc, rtph264pay, appsink */
void* gst_main(void* arg)
{
	GstElement* pipeline, * src, * convert, * enc, * pay, * sink;
	GstBus* bus;
	GstMessage* msg;
	GstStateChangeReturn ret;
	GstCaps* caps;

	/* 初始化Gstreamer */
	gst_init(NULL, NULL);

	/* 创建所需元素 */
	pipeline = gst_pipeline_new("trevi");
	src = gst_element_factory_make("v4l2src", "v4l2-source");
	convert = gst_element_factory_make("videoconvert", "video-convert");
	enc = gst_element_factory_make ("x264enc", "x264enc");
	pay = gst_element_factory_make("rtph264pay", "rtp-payloader");
	sink = gst_element_factory_make ("appsink", "appsink");

	if (!pipeline || !src || !convert || !enc || !pay || !sink) {
        g_printerr("Not all elements could be created.\n");
        return NULL;
    }

	/* 设置管道元素 */
	g_object_set(G_OBJECT(src), "device", "/dev/video0", NULL);		// 修改/dev/video*，可以切换使用USB摄像头 / 本机摄像头，通过v4l2-ctl --list-devices命令查看摄像头设备
	g_object_set(G_OBJECT(enc), "bitrate", 3000, "tune", 0x00000004, NULL);	// 比特率可更改，低比特率画面不出现卡顿，绿屏
	g_object_set(G_OBJECT(pay), "pt", 96, "mtu", 512, NULL);
	g_object_set(G_OBJECT(sink), "emit-signals", TRUE, NULL);		// 要发送信号需要设置该属性为TRUE
	g_signal_connect(sink, "new-sample", G_CALLBACK(new_sample_cb), (Queue*)arg);

	/* 将所有元素添加到管道内 */
	gst_bin_add_many(GST_BIN(pipeline), src, convert, enc, pay, sink, NULL);

	/* 限制摄像头采集参数 */
	caps = gst_caps_new_simple("video/x-raw",
							   "width", G_TYPE_INT, 640,
							   "height", G_TYPE_INT, 480,
							   "framerate", GST_TYPE_FRACTION, 30, 1,
							   NULL);
	if (!gst_element_link_filtered(src, convert, caps))
	{
		g_warning("Failed to link src and convert!");
	}
	
	/* 将 Pad 属性为 always 的元素进行链接 */
	if (!gst_element_link_many(convert, enc, pay, sink, NULL)) {
		g_printerr("Not all element could be linked.\n");
		return NULL;
	}

	/* 启动管道 */
	ret = gst_element_set_state(pipeline, GST_STATE_PLAYING);
  	if (ret == GST_STATE_CHANGE_FAILURE) {
		g_printerr("Unable to set the pipeline to the playing state.\n");
		gst_object_unref(pipeline);
		return NULL;
  	}

	/* 等到错误 / 到达媒体流末尾 */
	bus = gst_element_get_bus(pipeline);
  	msg =
		gst_bus_timed_pop_filtered(bus, GST_CLOCK_TIME_NONE,
		GstMessageType(GST_MESSAGE_ERROR | GST_MESSAGE_EOS));

	/* 打印错误 */
	if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR) {
		g_error("An error occurred!");
	}

	/* 释放所需要的资源 */
	gst_message_unref(msg);
	gst_object_unref(bus);
	gst_element_set_state(pipeline, GST_STATE_NULL);
	gst_object_unref(pipeline);

	return NULL;
}