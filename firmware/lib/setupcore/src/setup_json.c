#include "setup_json.h"

#include "json_writer.h"

size_t setup_json(setup_reason_t reason, const char *reason_ssid, const setup_network_t *nets,
                  size_t count, bool scanning, char *out, size_t out_size)
{
    json_writer_t w;
    json_writer_init(&w, out, out_size);
    json_writer_put(&w, "{\"reason\":\"%s\",\"reason_ssid\":", setup_reason_name(reason));
    json_writer_put_string(&w, reason_ssid != NULL ? reason_ssid : "", WIFI_SSID_MAX_LEN);
    json_writer_put(&w, ",\"scanning\":%s,\"networks\":[", scanning ? "true" : "false");
    for (size_t i = 0; i < count; i++) {
        json_writer_put(&w, "%s{\"ssid\":", i > 0 ? "," : "");
        json_writer_put_string(&w, nets[i].ssid, WIFI_SSID_MAX_LEN);
        json_writer_put(&w, ",\"rssi\":%d,\"secure\":%s}", nets[i].rssi,
                        nets[i].secure ? "true" : "false");
    }
    json_writer_put(&w, "]}");
    return json_writer_finish(&w);
}
