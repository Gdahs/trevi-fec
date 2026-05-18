#include <gst/gst.h>
#include <gst/app/gstappsrc.h>

typedef struct
{
    GstAppSrc** ptr;
    unsigned char* buffer_ptr;
    unsigned int  buffer_size;
} buffer_info;

void gst_push_data_to_appsrc(buffer_info* decdata_info);

void* gst_main(void* arg);
