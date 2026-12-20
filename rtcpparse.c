/*
 * rtcpparse.c: SAT>IP plugin for the Video Disk Recorder
 *
 * See the README file for copyright information and how to reach the author.
 *
 */

#include <stdlib.h>
#include <string.h>
#include <string>

#include "rtcpparse.h"

int SatipRtcpAppString(const unsigned char *bufferP, int lengthP, int *stringLengthP)
{
  int offset = 0;
  if (stringLengthP)
     *stringLengthP = 0;
  if (!bufferP)
     return -1;
  while (lengthP - offset >= 4) {
        const unsigned char *p = bufferP + offset;
        // Version
        unsigned int v = (p[0] >> 6) & 0x03;
        // Payload type
        unsigned int pt = p[1];
        // Length in 32-bit words minus one, converted to bytes
        int length = (((p[2] << 8) | p[3]) + 1) * 4;
        if (length > lengthP - offset)
           return -1; // truncated
        // V=2, APP = 204, name "SES1": SSRC (4), name (4), identifier (2), string length (2), string
        if ((v == 2) && (pt == 204) && (length >= 16) && !memcmp(p + 8, "SES1", 4)) {
           int stringLength = (p[14] << 8) | p[15];
           if ((stringLength > 0) && (stringLength <= length - 16)) {
              if (stringLengthP)
                 *stringLengthP = stringLength;
              return offset + 16;
              }
           return -1;
           }
        offset += length;
        }
  return -1;
}

// next number of a comma separated list at p; an empty field counts as 0
static bool ParseField(const char *&p, long &valueP, bool last)
{
  char *e = NULL;
  valueP = strtol(p, &e, 10);
  if (e == p) {
     if (*p != ',' && *p != ';' && *p)
        return false;
     valueP = 0;
     }
  if (last)
     return true;
  if (*e != ',')
     return false;
  p = e + 1;
  return true;
}

bool SatipParseTunerStatus(const char *stringP, int lengthP, sSatipTunerStatus *statusP)
{
  if (!stringP || (lengthP <= 0) || !statusP)
     return false;
  std::string s(stringP, strnlen(stringP, lengthP));
  size_t pos = s.find(";tuner=");
  if (pos == std::string::npos) {
     if (s.compare(0, 6, "tuner=") != 0)
        return false;
     pos = 0;
     }
  else
     pos += 1;
  const char *p = s.c_str() + pos + 6;
  long v[4];
  for (int i = 0; i < 4; ++i) {
      if (!ParseField(p, v[i], i == 3))
         return false;
      }
  statusP->frontend = (int)v[0];
  statusP->level = (v[1] < 0) ? 0 : (v[1] > 255) ? 255 : (int)v[1];
  statusP->lock = !!v[2];
  statusP->quality = (v[3] < 0) ? 0 : (v[3] > 15) ? 15 : (int)v[3];
  return true;
}
