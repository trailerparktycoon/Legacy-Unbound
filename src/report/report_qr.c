/* The issue form's link as a QR code (gdl_report.h), with Nayuki's
 * qrcodegen (third_party/, MIT). */
#include "gdl_report.h"
#include "qrcodegen.h"

#include <stdlib.h>

int gdl_report_qr(const char *text, unsigned char *modules)
{
    uint8_t *qr = (uint8_t *)malloc(qrcodegen_BUFFER_LEN_MAX), *tmp = (uint8_t *)malloc(qrcodegen_BUFFER_LEN_MAX);
    int size = 0;

    if (qr && tmp && qrcodegen_encodeText(text, tmp, qr, qrcodegen_Ecc_MEDIUM, qrcodegen_VERSION_MIN,
                                          qrcodegen_VERSION_MAX, qrcodegen_Mask_AUTO, true)) {
        size = qrcodegen_getSize(qr);
        for (int y = 0; y < size; y++)
            for (int x = 0; x < size; x++)
                modules[y * size + x] = qrcodegen_getModule(qr, x, y) ? 1 : 0;
    }
    free(qr);
    free(tmp);
    return size;
}
