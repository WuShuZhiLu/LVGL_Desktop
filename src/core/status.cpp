/**
 * @file    status.cpp
 * @brief   Shared status/error names
 */
#include <ldesk/status.h>

extern "C" const char *ldesk_status_name(ldesk_status_t status)
{
    switch (status)
    {
        case LDESK_OK: return "ok";
        case LDESK_ERR_ARGUMENT: return "argument";
        case LDESK_ERR_IO: return "io";
        case LDESK_ERR_DECODE: return "decode";
        case LDESK_ERR_UNSUPPORTED: return "unsupported";
        case LDESK_ERR_NOMEM: return "nomem";
        case LDESK_ERR_BUSY: return "busy";
        case LDESK_ERR_TIMEOUT: return "timeout";
        case LDESK_ERR_PERMISSION: return "permission";
        case LDESK_ERR_STATE: return "state";
        case LDESK_ERR_INTERNAL: return "internal";
        default: return "unknown";
    }
}
