// Test of the parsing of SAT>IP reception reports (rtcpparse.c), with valid and malformed input.
// Build and run in the plugin directory:
//   g++ -g -std=c++17 -fsanitize=address,undefined -I. -o rtcp-parse test/rtcp-parse.cc rtcpparse.c && ./rtcp-parse
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "rtcpparse.h"

static int fails = 0;
#define TEST(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } else printf("ok   %s\n", #c); } while (0)

// RTCP APP packet: V=2, PT=204, name, identifier 0, string length, string padded to 32 bits
static std::vector<unsigned char> App(const std::string &s, const char *name = "SES1", int lengthField = -1, int stringLength = -1)
{
  size_t padded = (s.size() + 3) & ~3u;
  std::vector<unsigned char> p(16 + padded, 0);
  int words = (int)(p.size() / 4) - 1;
  if (lengthField >= 0)
     words = lengthField;
  int sl = stringLength >= 0 ? stringLength : (int)s.size();
  p[0] = 0x80; p[1] = 204; p[2] = words >> 8; p[3] = words & 0xFF;
  p[4] = 0x12; p[5] = 0x34; p[6] = 0x56; p[7] = 0x78;
  memcpy(&p[8], name, 4);
  p[14] = sl >> 8; p[15] = sl & 0xFF;
  memcpy(&p[16], s.data(), s.size());
  return p;
}

static std::vector<unsigned char> ReceiverReport(void)
{
  std::vector<unsigned char> p(8, 0);
  p[0] = 0x80; p[1] = 201; p[3] = 1;
  return p;
}

int main(void)
{
  const std::string s2 = "ver=1.0;src=1;tuner=3,200,1,12,10818.00,v,dvbs2,8psk,on,0.35,22000,34;pids=0,16,17,18";
  int len = 0;
  sSatipTunerStatus st;

  // 1. valid packets
  std::vector<unsigned char> p = App(s2);
  int off = SatipRtcpAppString(p.data(), (int)p.size(), &len);
  TEST(off == 16 && len == (int)s2.size());
  TEST(SatipParseTunerStatus((const char *)p.data() + off, len, &st) && st.frontend == 3 && st.level == 200 && st.lock && st.quality == 12);
  // compound packet: receiver report first, then the APP packet
  std::vector<unsigned char> c = ReceiverReport();
  c.insert(c.end(), p.begin(), p.end());
  off = SatipRtcpAppString(c.data(), (int)c.size(), &len);
  TEST(off == 24 && len == (int)s2.size());
  // DVB-T2, DESCRIBE answer (SDP), not locked
  const char *sdp = "v=0\r\na=fmtp:33 ver=1.1;tuner=1,0,0,0,506.00,8,dvbt2,32k,qam256,1128,23,0,0,0;pids=0\r\n";
  TEST(SatipParseTunerStatus(sdp, (int)strlen(sdp), &st) && st.frontend == 1 && st.level == 0 && !st.lock && st.quality == 0);
  // string at the start, without "ver=": accepted
  TEST(SatipParseTunerStatus("tuner=2,100,1,15", 16, &st) && st.frontend == 2 && st.quality == 15);
  // out of range values are clamped
  TEST(SatipParseTunerStatus(";tuner=1,999,1,99", 17, &st) && st.level == 255 && st.quality == 15);
  TEST(SatipParseTunerStatus(";tuner=1,-5,1,-1", 16, &st) && st.level == 0 && st.quality == 0);
  // empty fields count as 0
  TEST(SatipParseTunerStatus(";tuner=1,,1,", 12, &st) && st.level == 0 && st.lock && st.quality == 0);

  // 2. malformed tuner strings: rejected, no crash (the old parser dereferenced NULL on the first two)
  TEST(!SatipParseTunerStatus("ver=1.0;src=1;tuner=1;pids=0", 28, &st));
  TEST(!SatipParseTunerStatus("ver=1.0;tuner=1,200", 19, &st));
  TEST(!SatipParseTunerStatus("ver=1.0;src=1", 13, &st));
  TEST(!SatipParseTunerStatus(";tuner=x,1,1,1", 14, &st));
  TEST(!SatipParseTunerStatus(NULL, 10, &st));
  TEST(!SatipParseTunerStatus("tuner=1,2,1,3", 0, &st));
  // length limits the string: the tuner part beyond lengthP is not read
  TEST(!SatipParseTunerStatus(s2.c_str(), 20, &st));
  // not NUL terminated: exact length, a byte that is not a digit follows
  char raw[16];
  memcpy(raw, ";tuner=1,2,1,3XXXX", 16);
  TEST(SatipParseTunerStatus(raw, 14, &st) && st.quality == 3);

  // 3. malformed RTCP packets: rejected, no over-read (ASan watches)
  for (int n = 0; n < 16; ++n) {  // every truncation of the header
      std::vector<unsigned char> t(p.begin(), p.begin() + n);
      TEST(SatipRtcpAppString(t.empty() ? NULL : t.data(), n, &len) == -1 && len == 0);
      }
  std::vector<unsigned char> t(p.begin(), p.end() - 8);  // length field larger than the datagram
  TEST(SatipRtcpAppString(t.data(), (int)t.size(), &len) == -1);
  std::vector<unsigned char> big = App(s2, "SES1", -1, 60000);  // string length larger than the packet
  TEST(SatipRtcpAppString(big.data(), (int)big.size(), &len) == -1);
  std::vector<unsigned char> small = App(s2, "SES1", 2);  // packet too short for the APP header
  TEST(SatipRtcpAppString(small.data(), (int)small.size(), &len) == -1);
  std::vector<unsigned char> other = App(s2, "XXXX");  // another APP name
  TEST(SatipRtcpAppString(other.data(), (int)other.size(), &len) == -1);
  std::vector<unsigned char> zero = App(s2, "SES1", -1, 0);
  TEST(SatipRtcpAppString(zero.data(), (int)zero.size(), &len) == -1);

  printf("%s (%d failures)\n", fails ? "FAILED" : "PASSED", fails);
  return !!fails;
}
