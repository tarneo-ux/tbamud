/**
* @file win32/crypt.c
* crypt(3) for Windows, which does not have one.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#include "crypt_des.h"

char *crypt(const char *key, const char *salt)
{
  static char hash[21];

  return __crypt_des(key, salt, hash);
}
