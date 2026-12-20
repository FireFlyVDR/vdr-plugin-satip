// Test of the frontend binding in server.c, linked with stand-ins for the VDR functions it uses.
// Build and run in the plugin directory, with the VDR headers installed:
//   g++ -g -std=c++17 -fsanitize=address,undefined -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 -DPLUGIN_NAME_I18N="\"satip\"" -I. \
//       -o frontend-binding test/frontend-binding.cc server.c config.c && ./frontend-binding
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vdr/tools.h>
#include <vdr/thread.h>
#include <vdr/sources.h>
#include "config.h"
#include "server.h"

// ---- stand-ins for VDR ----
int SysLogLevel = 3;
void syslog_with_tid(int, const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); printf("\n"); va_end(a); }
bool isempty(const char *s) { if (!s) return true; while (*s == ' ') s++; return !*s; }
cListObject::cListObject(void) { prev = next = NULL; }
cListObject::~cListObject() {}
void cListObject::Append(cListObject *o) { next = o; o->prev = this; }
void cListObject::Unlink(void) { if (next) next->prev = prev; if (prev) prev->next = next; next = prev = NULL; }
cRwLock::cRwLock(bool) {}
cRwLock::~cRwLock() {}
cStateLock::cStateLock(const char *) {}
cListBase::cListBase(const char *) { objects = lastObject = NULL; count = 0; needsLocking = NULL; useGarbageCollector = false; }
cListBase::~cListBase() { Clear(); }
void cListBase::Add(cListObject *o, cListObject *) { if (lastObject) lastObject->Append(o); else objects = o; lastObject = o; count++; }
void cListBase::Del(cListObject *o, bool d) { if (o == objects) objects = o->Next(); if (o == lastObject) lastObject = o->Prev(); o->Unlink(); if (d) delete o; count--; }
void cListBase::Move(int, int) {}
void cListBase::Clear(void) { while (objects) { cListObject *o = objects->Next(); delete objects; objects = o; } lastObject = NULL; count = 0; }
cString::cString(const char *S, bool T) { s = T ? (char *)S : S ? strdup(S) : NULL; }
cString::cString(const cString &S) { s = S.s ? strdup(S.s) : NULL; }
cString::~cString() { free(s); }
cString &cString::operator=(const cString &S) { if (this != &S) { free(s); s = S.s ? strdup(S.s) : NULL; } return *this; }
cString &cString::operator=(cString &&S) { if (this != &S) { free(s); s = S.s; S.s = NULL; } return *this; }
cString &cString::operator=(const char *S) { if (s != S) { free(s); s = S ? strdup(S) : NULL; } return *this; }
cString cString::sprintf(const char *f, ...) { va_list a; va_start(a, f); char *b = NULL; if (vasprintf(&b, f, a) < 0) b = NULL; va_end(a); return cString(b, true); }
cTimeMs::cTimeMs(int) { begin = 0; }
void cTimeMs::Set(int) {}
uint64_t cTimeMs::Elapsed(void) const { return 0; }
int cSource::FromString(const char *s) {  // "S19.2E" -> sat code with position, as VDR does
  if (!s || !*s) return 0;
  int code = (int(s[0]) << 24);
  if (s[0] == 'S') { int p = int(atof(s + 1) * 10 + 0.5); if (strchr(s, 'W')) p = -p; code |= (p & 0xFFFF); }
  return code;
}
cString cSource::ToString(int c) {
  char t = (c >> 24) & 0xFF;
  if (t == 'S') { int p = c & 0xFFFF; if (p & 0x8000) p -= 0x10000; return cString::sprintf("S%d.%d%c", abs(p) / 10, abs(p) % 10, p < 0 ? 'W' : 'E'); }
  return cString::sprintf("%c", t);
}

cString &cString::Append(const char *S) { if (S) { size_t l = s ? strlen(s) : 0; s = (char *)realloc(s, l + strlen(S) + 1); strcpy(s + l, S); } return *this; }

// ---- test ----
static int fails = 0;
#define TEST(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } else printf("ok   %s\n", #c); } while (0)

int main(void)
{
  int S19 = cSource::FromString("S19.2E"), S28 = cSource::FromString("S28.2E"), S13 = cSource::FromString("S13.0E"), T = cSource::FromString("T");
  int fe;

  // 1. classic config, no binding: behaviour as before (no fe=, no CanAssign limit)
  {
  cSatipServer s(NULL, "192.0.2.1", 554, "DVBS2-2", "S19.2E,S28.2E", "OctopusNet", 0);
  TEST(!strcmp(s.Filters(), "S19.2E,S28.2E"));
  fe = -1; TEST(s.Assign(1, S19, 0, &fe) && fe == 0);
  fe = -1; TEST(s.Assign(2, S28, 0, &fe) && fe == 0);
  TEST(!s.Assign(3, S19, 0));
  TEST(s.CanAssign(3, S19, 0));  // unchanged: VDR is not told about the server's frontends
  TEST(!s.Matches(S13) && !s.Matches(T));
  }
  // 2. one Octopus, inputs 1-2 on 19.2E, 3-4 on 28.2E
  {
  cSatipServer s(NULL, "192.0.2.1", 554, "DVBS2-4", "S19.2E@1-2,S28.2E@3+4", "OctopusNet", 0);
  printf("filters: %s\n", s.Filters());
  TEST(!strcmp(s.Filters(), "S19.2E@1-2,S28.2E@3+4"));
  TEST(s.Matches(S19) && s.Matches(S28) && !s.Matches(S13) && !s.Matches(T));
  fe = 0; TEST(s.Assign(0, S19, 0, &fe) && fe == 1);
  fe = 0; TEST(s.Assign(1, S19, 0, &fe) && fe == 2);
  fe = 0; TEST(!s.Assign(2, S19, 0, &fe));                  // both 19.2E frontends reserved; 28.2E ones not taken
  TEST(!s.CanAssign(2, S19, 0) && s.CanAssign(2, S28, 0));  // what VDR is told for device 2
  TEST(s.CanAssign(0, S19, 0));                             // device 0 holds one
  fe = 0; TEST(s.Assign(2, S28, 0, &fe) && fe == 3);
  fe = 0; TEST(s.Assign(3, S28, 0, &fe) && fe == 4);
  fe = 0; TEST(s.Assign(0, S19, 0, &fe) && fe == 1);        // retune on the same satellite: same frontend
  // device 0 cannot move to 28.2E while both are taken, and keeps its 19.2E frontend
  TEST(!s.CanAssign(0, S28, 0));
  TEST(!s.Assign(0, S28, 0));
  fe = 0; TEST(s.Assign(0, S19, 0, &fe) && fe == 1);
  // device 3 ends: device 0 moves to 28.2E, its 19.2E frontend is free at once
  s.Detach(3);
  fe = 0; TEST(s.Assign(0, S28, 0, &fe) && fe == 4);
  TEST(s.CanAssign(5, S19, 0));
  fe = 0; TEST(s.Assign(5, S19, 0, &fe) && fe == 1);
  // tuner connects after its reservation was cleared (release, then SETUP): it books the fe= it asked for
  s.Detach(1);
  s.Attach(1, S19, 2);
  TEST(!s.CanAssign(6, S19, 0));
  fe = 0; TEST(s.Assign(1, S19, 0, &fe) && fe == 2);
  // a device attaching another frontend than it held gives the old one back
  s.Attach(5, S19, 2);   // logged as taken over from device 1
  fe = 0; TEST(s.Assign(6, S19, 0, &fe) && fe == 1);
  }
  // 3. ranges and lists: "@1+3" and "@2+4"
  {
  cSatipServer s(NULL, "192.0.2.1", 554, "DVBS2-4", "S19.2E@1+3,S28.2E@2+4", "OctopusNet", 0);
  fe = 0; TEST(s.Assign(0, S28, 0, &fe) && fe == 2);
  fe = 0; TEST(s.Assign(1, S19, 0, &fe) && fe == 1);
  fe = 0; TEST(s.Assign(2, S19, 0, &fe) && fe == 3);
  fe = 0; TEST(s.Assign(3, S28, 0, &fe) && fe == 4);
  }
  // 4. dual box DVBS2-2,DVBT2-2: binding on satellite frontends only, DVB-T unchanged
  {
  cSatipServer s(NULL, "192.0.2.1", 554, "DVBS2-2,DVBT2-2", "S28.2E@2,T", "OctopusNet", 0);
  fe = -1; TEST(s.Assign(1, S28, 0, &fe) && fe == 2);
  fe = -1; TEST(s.Assign(2, S28, 0, &fe) && fe == 1);  // frontend 1 unbound: any source, but requested by number
  fe = -1; TEST(s.Assign(3, T, 1, &fe) && fe == 0);    // DVB-T2: no binding, server picks
  fe = -1; TEST(s.Assign(4, T, 1, &fe) && fe == 0);
  TEST(!s.Assign(5, T, 1));
  // device 3 moves from DVB-T2 to satellite: its DVB-T2 frontend is free (was kept before)
  s.Detach(1);
  TEST(s.Assign(3, S28, 0));
  TEST(s.Assign(5, T, 1));
  // attach picks the delivery system of the source, not the first one with a free slot
  s.Detach(5);
  s.Attach(6, T, 0);
  TEST(!s.CanAssign(7, S28, 0));  // DVB-S2 frontends: 2 (device 3) and 1 (device 2), untouched
  TEST(s.Assign(6, T, 1) && !s.Assign(7, T, 1));
  // detach frees every delivery system
  s.Detach(6);
  TEST(s.Assign(7, T, 1));
  }
  // 5. bad bindings are ignored with an error, the rest works
  {
  cSatipServer s(NULL, "192.0.2.1", 554, "DVBS2-2", "S19.2E@5,S28.2E@2", "OctopusNet", 0);
  fe = 0; TEST(s.Assign(1, S28, 0, &fe) && fe == 2);
  fe = 0; TEST(s.Assign(2, S19, 0, &fe) && fe == 1);   // frontend 1 unbound
  }
  printf("%s (%d failures)\n", fails ? "FAILED" : "PASSED", fails);
  return !!fails;
}
