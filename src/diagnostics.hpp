#pragma once

// Initialize once, before starting the UI or any workers.
void rc_log_initialize();
const wchar_t *rc_log_path();

// Pass fixed descriptions and diagnostic metadata only. Never pass
// credentials, URLs, request/response data or text from an edit control.
#ifdef __GNUC__
__attribute__((format(gnu_printf, 2, 3)))
#endif
void rc_log(const char *category, const char *format, ...);
