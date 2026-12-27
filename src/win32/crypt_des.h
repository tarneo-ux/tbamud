/* From musl libc 1.2.6, src/crypt/crypt_des.h.  Changed for tbaMUD: "hidden"
 * removed and __crypt_des() declared. */
#ifndef CRYPT_DES_H
#define CRYPT_DES_H

#include <stdint.h>

struct expanded_key {
	uint32_t l[16], r[16];
};

void __des_setkey(const unsigned char *, struct expanded_key *);
void __do_des(uint32_t, uint32_t, uint32_t *, uint32_t *,
                     uint32_t, uint32_t, const struct expanded_key *);

char *__crypt_des(const char *key, const char *setting, char *output);

#endif
