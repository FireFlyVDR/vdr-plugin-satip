/*
 * rtcpparse.h: SAT>IP plugin for the Video Disk Recorder
 *
 * See the README file for copyright information and how to reach the author.
 *
 * Parsing of untrusted SAT>IP reception reports, without VDR dependencies.
 */

#ifndef __SATIP_RTCPPARSE_H
#define __SATIP_RTCPPARSE_H

// Offset of the string in the first "SES1" APP packet, -1 if none or malformed
int SatipRtcpAppString(const unsigned char *bufferP, int lengthP, int *stringLengthP);

struct sSatipTunerStatus {
  int frontend;  // feID
  int level;     // 0..255
  bool lock;
  int quality;   // 0..15
};

// Parses "tuner=<feID>,<level>,<lock>,<quality>"; the string needs no NUL
bool SatipParseTunerStatus(const char *stringP, int lengthP, sSatipTunerStatus *statusP);

#endif // __SATIP_RTCPPARSE_H
