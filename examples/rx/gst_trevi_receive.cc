#include "gst_trevi_receive.h"

static gboolean link_elements_with_filter(GstElement *element1, GstElement *element2, GstCaps *caps) 
{
	gboolean link_state;
	link_state = gst_element_link_filtered(element1, element2, caps);
	return link_state;
}

static void pad_added_handler(GstElement *src, GstPad *new_pad, GstElement *sink) 
{
	GstPad *sink_pad = gst_element_get_static_pad(sink, "sink");
	GstPadLinkReturn ret;

	g_print("Received new pad '%s' from '%s':\n", GST_PAD_NAME(new_pad), GST_ELEMENT_NAME(src));

	/* 如果该 sink pad 已经被链接则忽略 */
	if (gst_pad_is_linked(sink_pad)) {
		g_print("We are already linked. Ignoring.\n");
		goto exit;
	}

	/* 如果该 sink pad 没有被链接，则将新生成的 pad 与其链接 */
	ret = gst_pad_link(new_pad, sink_pad);
	if (GST_PAD_LINK_FAILED(ret)) {
		g_print("link failed.\n");
	} else {
		g_print("Link succeeded.\n");
	}

	exit:
		/* 解引用 sink pad */
		gst_object_unref(sink_pad);
}

void gst_push_data_to_appsrc(buffer_info *decdata_info)
{
	// g_print("ready to push data to appsrc!\n");
	static GstClockTime timestamp = 0;
	GstBuffer *buffer;
	guint size;
	GstFlowReturn ret;

	size = decdata_info->buffer_size;
	buffer = gst_buffer_new_allocate(NULL, size, NULL);
	gst_buffer_fill(buffer, 0, decdata_info->buffer_ptr, size);		// 将在缓冲区中的译码数据复制到GstBuffer内

	GST_BUFFER_PTS(buffer) = timestamp;
	// 需要注意一下时间戳
	GST_BUFFER_DURATION(buffer) = gst_util_uint64_scale_int(3, GST_SECOND, 1);
	// GST_BUFFER_DURATION(buffer) = gst_util_uint64_scale_int(1, GST_SECOND,10);

	timestamp += GST_BUFFER_DURATION(buffer);

	g_signal_emit_by_name(*(decdata_info->ptr), "push-buffer", buffer, &ret);
	// ret = gst_app_src_push_buffer(*(decdata_info->ptr), buffer);
	gst_buffer_unref(buffer);

	g_assert(ret ==  GST_FLOW_OK);
}

void * gst_main(void * arg)
{
	// GstElement *pipeline, *src, *depay, *dec, *convert, *sink;
	GstElement *pipeline, *depay, *dec, *convert, *sink;
	// GstAppSrc *src = *((*(buffer_info *)arg).ptr);
	GstBus *bus;
	GstMessage *msg;
	GstStateChangeReturn ret;
	

	/* 初始化Gstreamer */
	gst_init(NULL, NULL);

	/* 创建所需元素 */
	pipeline = gst_pipeline_new("trevi");
	GstAppSrc *src = (GstAppSrc *)gst_element_factory_make("appsrc", "app-source");
	*((*(buffer_info *)arg).ptr) = src;
	// printf("In cc files, the address of src is : %p\n", src);
	// *((*(buffer_info *)arg).ptr) = (GstAppSrc *)gst_element_factory_make("appsrc", "udp-source");
	// printf("In cc files, the address of src is : %p\n", *((*(buffer_info *)arg).ptr));

	depay = gst_element_factory_make("rtph264depay", "rtp-depayloader");
	dec = gst_element_factory_make ("decodebin", "decoder");
	convert = gst_element_factory_make("videoconvert", "video-convert");
	sink = gst_element_factory_make ("autovideosink", "video-output");

	if (!pipeline || !src || !depay || !dec || !convert || !sink) {
        g_printerr("Not all elements could be created.\n");
		return NULL;
    }

	/* 设置管道元素 */
	g_object_set(G_OBJECT(src),
               "stream-type", 0,
               "is-live", TRUE,
               "format", GST_FORMAT_TIME,
               nullptr);
	// g_signal_connect (src, "need-data", G_CALLBACK(gst_push_data_to_appsrc), NULL);
	// g_object_set(G_OBJECT(src), "port", 5002, NULL);
	g_object_set(G_OBJECT(sink), "sync", 0, NULL);

	/* 将所有元素添加到管道内 */
	gst_bin_add_many(GST_BIN(pipeline), (GstElement *)src, depay, dec, convert, sink, NULL);
	
	/* 将 Pad 属性为 always 的元素进行链接 */
	if (!gst_element_link(convert, sink)) {
		g_printerr("convert and sink could not be linked.\n");
		return NULL;
	}

	/* 通过 filter 对src和depay的 pad 进行限制，相当于 pad negotiation */
	GstCaps *caps = 
		gst_caps_new_simple("application/x-rtp",
							"media", G_TYPE_STRING, "video",
							"clock-rate", G_TYPE_INT, 90000,
							"encoding-name", G_TYPE_STRING, "H264",
							NULL);
	if (!link_elements_with_filter((GstElement *)src, depay, caps)) {
		g_printerr("Failed to link src and depay with filter");
		return NULL;
	}

	/* 对 pad 属性为sometimes的元素进行链接，需要使用回调函数来链接 */
	g_signal_connect(dec, "pad-added", G_CALLBACK(pad_added_handler), convert);
	gst_pad_link(gst_element_get_static_pad(depay, "src"), gst_element_get_static_pad(dec, "sink"));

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
	gst_caps_unref(caps);
	gst_message_unref(msg);
	gst_object_unref(bus);
	gst_element_set_state(pipeline, GST_STATE_NULL);
	gst_object_unref(GST_OBJECT(pipeline));

	return NULL;
}
