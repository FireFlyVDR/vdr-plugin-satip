/*
 * server.c: SAT>IP plugin for the Video Disk Recorder
 *
 * See the README file for copyright information and how to reach the author.
 *
 */

#include <vdr/sources.h>

#include "config.h"
#include "common.h"
#include "log.h"
#include "server.h"

// --- cSatipFrontends --------------------------------------------------------

cSatipFrontends::cSatipFrontends(void)
{
   numDevices = 0;
   pinned = false;
   memset(sourcesBound, 0, sizeof(sourcesBound));
}

bool cSatipFrontends::Init(const char *Type, int NumDevices)
{
   numDevices = constrain(NumDevices, 0, SATIP_MAX_DEVICES);
   type = Type;
   for(int i = 0; i < numDevices; i++) {
      devicesAssigned[i] = -1;
      devicesAttached[i] = false;
   }
   return true;
}

bool cSatipFrontends::Bind(int frontendP, int sourceP)
{
   // frontendP counts from 1, like "fe="
   if (frontendP < 1 || frontendP > numDevices)
      return false;
   int *sources = sourcesBound[frontendP - 1];
   for (int j = 0; j < eMaxSourcesPerFrontend; j++) {
      if (!sources[j])
         sources[j] = sourceP;
      if (sources[j] == sourceP) {
         // request all frontends by number, or the server may hand out a bound one
         pinned = true;
         return true;
      }
   }
   return false;
}

bool cSatipFrontends::ProvidesSource(int indexP, int sourceP)
{
   if (!sourceP || !sourcesBound[indexP][0])
      return true;
   for (int j = 0; j < eMaxSourcesPerFrontend && sourcesBound[indexP][j]; j++) {
      if (sourcesBound[indexP][j] == sourceP)
         return true;
   }
   return false;
}

void cSatipFrontends::Free(int indexP)
{
   devicesAssigned[indexP] = -1;
   devicesAttached[indexP] = false;
}

bool cSatipFrontends::Assign(int deviceIdP, int sourceP, int *frontendP)
{
   int held = -1;
   int nextFree = -1;
   for(int i = 0; i < numDevices; i++) {
      if (devicesAssigned[i] == deviceIdP) {
         if (ProvidesSource(i, sourceP)) {
            if (frontendP)
               *frontendP = pinned ? i + 1 : 0;
            debug9("%s %s-%u found assigned, deviceID list: %s [device %u]", __PRETTY_FUNCTION__, *type, numDevices, *DeviceIDList(), deviceIdP);
            return true;
         }
         held = i; // held, but wired to another source
      }
      else if (devicesAssigned[i] == -1 && ProvidesSource(i, sourceP)) {
         // prefer bound frontends, keep unbound ones for other sources
         if (nextFree == -1 || (!sourcesBound[nextFree][0] && sourcesBound[i][0]))
            nextFree = i;
      }
   }
   if (nextFree > -1) {
      if (held > -1)
         Free(held);
      devicesAssigned[nextFree] = deviceIdP;
      if (frontendP)
         *frontendP = pinned ? nextFree + 1 : 0;
      debug9("%s %s-%u assigned, deviceID list: %s [device %u]", __PRETTY_FUNCTION__, *type, numDevices, *DeviceIDList(), deviceIdP);
      return true;
   }
   debug9("%s %s-%u NOT assigned, deviceID list: %s [device %u]", __PRETTY_FUNCTION__, *type, numDevices, *DeviceIDList(), deviceIdP);
   return false;
}

bool cSatipFrontends::CanAssign(int deviceIdP, int sourceP)
{
   if (!pinned)
      return numDevices > 0;
   for(int i = 0; i < numDevices; i++) {
      if (ProvidesSource(i, sourceP) && (devicesAssigned[i] == -1 || devicesAssigned[i] == deviceIdP))
         return true;
   }
   return false;
}

bool cSatipFrontends::IsAssigned(int deviceIdP)
{
   for(int i = 0; i < numDevices; i++) {
      if (devicesAssigned[i] == deviceIdP)
         return true;
   }
   return false;
}

bool cSatipFrontends::Attach(int deviceIdP, int frontendP)
{ //
   if (pinned && frontendP > 0 && frontendP <= numDevices) {
      int i = frontendP - 1;
      if (devicesAssigned[i] != -1 && devicesAssigned[i] != deviceIdP)
         error("%s %s-%u frontend %d taken over from device %d, deviceID list: %s [device %u]", __PRETTY_FUNCTION__, *type, numDevices, frontendP, devicesAssigned[i], *DeviceIDList(), deviceIdP);
      for(int j = 0; j < numDevices; j++) {
         if (j != i && devicesAssigned[j] == deviceIdP)
            Free(j);
      }
      devicesAssigned[i] = deviceIdP;
      devicesAttached[i] = true;
      debug9("%s %s-%u attached frontend %d, deviceID list: %s [device %u]", __PRETTY_FUNCTION__, *type, numDevices, frontendP, *DeviceIDList(), deviceIdP);
      return true;
   }
   for(int i = 0; i < numDevices; i++) {
      if (devicesAssigned[i] == deviceIdP) {
         devicesAttached[i] = true;
         debug9("%s %s-%u attached, deviceID list: %s [device %u]", __PRETTY_FUNCTION__, *type, numDevices, *DeviceIDList(), deviceIdP);
         return true;
      }
   }
   for(int i = 0; i < numDevices; i++) {
      if (!devicesAttached[i]) {
         devicesAttached[i] = true;
         devicesAssigned[i] = deviceIdP;
         debug9("%s %s-%u attached unassigned, deviceID list:     %s [device %u]", __PRETTY_FUNCTION__, *type, numDevices, *DeviceIDList(), deviceIdP);
         info("%s %s-%u attached unassigned, deviceID list:     %s [device %u]", __PRETTY_FUNCTION__, *type, numDevices, *DeviceIDList(), deviceIdP);
         return true;
      }
   }
   error("%s %s-%u NOT attached, deviceID list: %s [device %u]", __PRETTY_FUNCTION__, *type, numDevices, *DeviceIDList(), deviceIdP);
   return false;
}

bool cSatipFrontends::Detach(int deviceIdP)
{ //
   for(int i = 0; i < numDevices; i++) {
      if (devicesAssigned[i] == deviceIdP) {
         Free(i);
         debug9("%s %s-%u detached, deviceID list: %s [device %u]", __PRETTY_FUNCTION__, *type, numDevices, *DeviceIDList(), deviceIdP);
         return true;
      }
   }
   debug9("%s %s-%u NOT detached, deviceID list: %s [device %u]", __PRETTY_FUNCTION__, *type, numDevices, *DeviceIDList(), deviceIdP);
   return false;
}

cString cSatipFrontends::DeviceIDList(void)
{
   cString deviceIdList = "";
   if (numDevices) {
      for(int i = 0; i < numDevices; i++) {
         deviceIdList.Append(cString::sprintf(" %2d:%c", devicesAssigned[i], devicesAttached[i]?'A':'D'));
      }
   }
   return deviceIdList;
}

// --- cSatipServer -----------------------------------------------------------

cSatipServer::cSatipServer(const char *srcAddressP, const char *addressP, const int portP, const char *modelP, const char *filtersP, const char *descriptionP, const int quirkP)
: srcAddressM((srcAddressP && *srcAddressP) ? srcAddressP : ""),
  addressM((addressP && *addressP) ? addressP : "0.0.0.0"),
  modelM((modelP && *modelP) ? modelP : "DVBS-1"),
  filtersM((filtersP && *filtersP) ? filtersP : ""),
  descriptionM(!isempty(descriptionP) ? descriptionP : "MyBrokenHardware"),
  quirksM(""),
  portM(portP),
  quirkM(quirkP),
  hasCiM(false),
  activeM(true),
  createdM(time(NULL)),
  lastSeenM(0)
{
  memset(sourceFiltersM, 0, sizeof(sourceFiltersM));
  if (!isempty(*filtersM)) {
     char *s, *p = strdup(*filtersM);
     char *r = strtok_r(p, ",", &s);
     unsigned int i = 0;
     bool bound = false;
     while (r) {
           char *fe = strchr(r, '@');  // "S19.2E@1-2"
           if (fe) {
              *fe = 0;
              bound = true;
              }
           int t = cSource::FromString(skipspace(r));
           if (t && i < ELEMENTS(sourceFiltersM))
              sourceFiltersM[i++] = t;
           r = strtok_r(NULL, ",", &s);
           }
     if (i) {
        filtersM = "";
        for (unsigned int j = 0; j < i; ++j)
            filtersM = cString::sprintf("%s%s%s", *filtersM, isempty(*filtersM) ? "" : ",", *cSource::ToString(sourceFiltersM[j]));
        if (bound)
           filtersM = filtersP;
        debug3("%s filters=%s", __PRETTY_FUNCTION__, *filtersM);
        }
     FREE_POINTER(p);
     }
  if (!SatipConfig.GetDisableServerQuirks()) {
     // These devices contain a session id bug:
     // Inverto Airscreen Server IDL 400 ?
     // Elgato EyeTV Netstream 4Sat ?
     if (strstr(*descriptionM, "GSSBOX") ||                    // Grundig Sat Systems GSS.box DSI 400
         strstr(*descriptionM, "DIGIBIT") ||                   // Telestar Digibit R1
         strstr(*descriptionM, "Multibox-") ||                 // Inverto IDL-400s: Multibox-<MMAACC>:SAT>IP
         strstr(*descriptionM, "Triax SatIP Converter")        // Triax TSS 400
        )
        quirkM |= eSatipQuirkSessionId;
     // These devices contain support for RTP over TCP:
     if (strstr(*descriptionM, "minisatip") ||                 // minisatip server
         strstr(*descriptionM, "DVBViewer")                    // DVBViewer Media Server
        )
        quirkM |= eSatipQuirkRtpOverTcp;
     // These devices contain a play (add/delpids) parameter bug:
     if (strstr(*descriptionM, "FRITZ!WLAN Repeater DVB-C") || // FRITZ!WLAN Repeater DVB-C
         strstr(*descriptionM, "fritzdvbc")                    // FRITZ!WLAN Repeater DVB-C (old firmware)
        )
        quirkM |= eSatipQuirkPlayPids;
     // These devices contain a frontend locking bug:
     if (strstr(*descriptionM, "FRITZ!WLAN Repeater DVB-C") || // FRITZ!WLAN Repeater DVB-C
         strstr(*descriptionM, "fritzdvbc") ||                 // FRITZ!WLAN Repeater DVB-C (old firmware)
         strstr(*descriptionM, "Schwaiger Sat>IP Server")      // Schwaiger MS41IP
        )
        quirkM |= eSatipQuirkForceLock;
     // These devices support the X_PMT protocol extension:
     if (strstr(*descriptionM, "OctopusNet") ||                // Digital Devices OctopusNet
         strstr(*descriptionM, "octonet-pro") ||               // Digital Devices OctopusNet with Firmware 2.x
         strstr(*descriptionM, "minisatip")                    // minisatip server
        )
        quirkM |= eSatipQuirkCiXpmt;
     // These devices support the TNR protocol extension:
     if (strstr(*descriptionM, "DVBViewer")                    // DVBViewer Media Server
        )
        quirkM |= eSatipQuirkCiTnr;
     // These devices don't support auto-detection of pilot tones:
     if (strstr(*descriptionM, "GSSBOX") ||                    // Grundig Sat Systems GSS.box DSI 400
         strstr(*descriptionM, "DIGIBIT") ||                   // Telestar Digibit R1
         strstr(*descriptionM, "Multibox-") ||                 // Inverto IDL-400s: Multibox-<MMAACC>:SAT>IP
         strstr(*descriptionM, "Triax SatIP Converter") ||     // Triax TSS 400
         strstr(*descriptionM, "KATHREIN SatIP Server")        // Kathrein ExIP 414/E
        )
        quirkM |= eSatipQuirkForcePilot;
     // These devices require TEARDOWN before new PLAY command:
     if (strstr(*descriptionM, "FRITZ!WLAN Repeater DVB-C") || // FRITZ!WLAN Repeater DVB-C
         strstr(*descriptionM, "fritzdvbc")                    // FRITZ!WLAN Repeater DVB-C (old firmware)
        )
        quirkM |= eSatipQuirkTearAndPlay;
     }
  if ((quirkM & eSatipQuirkMask) & eSatipQuirkSessionId)
     quirksM = cString::sprintf("%s%sSessionId", *quirksM, isempty(*quirksM) ? "" : ",");
  if ((quirkM & eSatipQuirkMask) & eSatipQuirkPlayPids)
     quirksM = cString::sprintf("%s%sPlayPids", *quirksM, isempty(*quirksM) ? "" : ",");
  if ((quirkM & eSatipQuirkMask) & eSatipQuirkForceLock)
     quirksM = cString::sprintf("%s%sForceLock", *quirksM, isempty(*quirksM) ? "" : ",");
  if ((quirkM & eSatipQuirkMask) & eSatipQuirkRtpOverTcp)
     quirksM = cString::sprintf("%s%sRtpOverTcp", *quirksM, isempty(*quirksM) ? "" : ",");
  if ((quirkM & eSatipQuirkMask) & eSatipQuirkCiXpmt)
     quirksM = cString::sprintf("%s%sCiXpmt", *quirksM, isempty(*quirksM) ? "" : ",");
  if ((quirkM & eSatipQuirkMask) & eSatipQuirkCiTnr)
     quirksM = cString::sprintf("%s%sCiTnr", *quirksM, isempty(*quirksM) ? "" : ",");
  if ((quirkM & eSatipQuirkMask) & eSatipQuirkForcePilot)
     quirksM = cString::sprintf("%s%sForcePilot", *quirksM, isempty(*quirksM) ? "" : ",");
  debug3("%s description=%s quirks=%s", __PRETTY_FUNCTION__, *descriptionM, *quirksM);
  // These devices support external CI
  if (strstr(*descriptionM, "OctopusNet") ||            // Digital Devices OctopusNet
      strstr(*descriptionM, "octonet-pro") ||           // Digital Devices OctopusNet with Firmware 2.x
      strstr(*descriptionM, "minisatip") ||             // minisatip server
      strstr(*descriptionM, "DVBViewer")                // DVBViewer Media Server
     ) {
     hasCiM = true;
     }
  char *s, *p = strdup(*modelM);
  char *r = strtok_r(p, ",", &s);
  while (r) {
        char *c;
        if (c = strstr(r, "DVBS2-")) {
           int count = atoi(c + 6);
           frontends[eSatipFrontendDVBS2].Init("DVBS2", count);
           }
        else if (c = strstr(r, "DVBT-")) {
           int count = atoi(c + 5);
           frontends[eSatipFrontendDVBT].Init("DVBT", count);
           }
        else if (c = strstr(r, "DVBT2-")) {
           int count = atoi(c + 6);
           frontends[eSatipFrontendDVBT2].Init("DVBT2", count);
           }
        else if (c = strstr(r, "DVBC-")) {
           int count = atoi(c + 5);
           frontends[eSatipFrontendDVBC].Init("DVBC", count);
           }
        else if (c = strstr(r, "DVBC2-")) {
           int count = atoi(c + 6);
           frontends[eSatipFrontendDVBC2].Init("DVBC2", count);
           }
        else if (c = strstr(r, "ATSC-")) {
           int count = atoi(c + 5);
           frontends[eSatipFrontendATSC].Init("ATSC", count);
           }
        r = strtok_r(NULL, ",", &s);
        }
  FREE_POINTER(p);
  if (strchr(*filtersM, '@'))
     BindFrontends(*filtersM);
}

void cSatipServer::BindFrontends(const char *filtersP)
{
  // e.g. "S19.2E@1-2,S28.2E@3+4"
  char *s, *p = strdup(filtersP);
  char *r = strtok_r(p, ",", &s);
  while (r) {
        char *fe = strchr(r, '@');
        if (fe) {
           *fe++ = 0;
           int source = cSource::FromString(skipspace(r));
           if (!cSource::IsType(source, 'S'))
              error("Frontend binding '%s@%s' ignored: only satellite sources can be bound", r, fe);
           else {
              char *s2, *r2 = strtok_r(fe, "+", &s2);
              while (r2) {
                    int first = atoi(r2), last = first;
                    char *dash = strchr(r2, '-');
                    if (dash)
                       last = atoi(dash + 1);
                    for (int n = first; (n > 0) && (n <= last); ++n) {
                        if (frontends[eSatipFrontendDVBS2].Bind(n, source))
                           debug3("%s DVB-S2 frontend #%d bound to %s", __PRETTY_FUNCTION__, n, *cSource::ToString(source));
                        else
                           error("Frontend binding: no DVB-S2 frontend #%d for %s", n, *cSource::ToString(source));
                        }
                    r2 = strtok_r(NULL, "+", &s2);
                    }
              }
           }
        r = strtok_r(NULL, ",", &s);
        }
  FREE_POINTER(p);
}

cSatipServer::~cSatipServer()
{
}

int cSatipServer::Compare(const cListObject &listObjectP) const
{
  const cSatipServer *s = (const cSatipServer *)&listObjectP;
  int result = strcasecmp(*addressM, *s->addressM);
  if (!result) {
     result = strcasecmp(*modelM, *s->modelM);
     if (!result)
        result = strcasecmp(*descriptionM, *s->descriptionM);
     }
  return result;
}

bool cSatipServer::IsValidSource(int sourceP)
{
  if (sourceFiltersM[0]) {
     for (unsigned int i = 0; i < ELEMENTS(sourceFiltersM); ++i) {
         if (sourceP == sourceFiltersM[i]) {
            return true;
            }
         }
     return false;
     }
  return true;
}

bool cSatipServer::Assign(int deviceIdP, int sourceP, int systemP, int *frontendP)
{
  int assigned = -1;
  if (frontendP)
     *frontendP = 0;
  if (IsValidSource(sourceP)) {
     if (cSource::IsType(sourceP, 'S')) {
        if (frontends[eSatipFrontendDVBS2].Assign(deviceIdP, sourceP, frontendP))
           assigned = eSatipFrontendDVBS2;
        }
     else if (cSource::IsType(sourceP, 'T')) {
        if (!systemP && frontends[eSatipFrontendDVBT].Assign(deviceIdP))
           assigned = eSatipFrontendDVBT;
        else if (frontends[eSatipFrontendDVBT2].Assign(deviceIdP))
           assigned = eSatipFrontendDVBT2;
        }
     else if (cSource::IsType(sourceP, 'C')) {
        if (!systemP && frontends[eSatipFrontendDVBC].Assign(deviceIdP))
           assigned = eSatipFrontendDVBC;
        else if (frontends[eSatipFrontendDVBC2].Assign(deviceIdP))
           assigned = eSatipFrontendDVBC2;
        }
     else if (cSource::IsType(sourceP, 'A')) {
        if (frontends[eSatipFrontendATSC].Assign(deviceIdP))
           assigned = eSatipFrontendATSC;
        }
     }
  if (assigned < 0)
     return false;
  // a device uses one frontend at a time
  for (int i = 0; i < eSatipFrontendCount; ++i) {
      if (i != assigned && frontends[i].IsAssigned(deviceIdP))
         frontends[i].Detach(deviceIdP);
      }
  return true;
}

bool cSatipServer::CanAssign(int deviceIdP, int sourceP, int systemP)
{
  if (IsValidSource(sourceP)) {
     if (cSource::IsType(sourceP, 'S'))
        return frontends[eSatipFrontendDVBS2].CanAssign(deviceIdP, sourceP);
     else if (cSource::IsType(sourceP, 'T'))
        return (!systemP && frontends[eSatipFrontendDVBT].CanAssign(deviceIdP, sourceP)) || frontends[eSatipFrontendDVBT2].CanAssign(deviceIdP, sourceP);
     else if (cSource::IsType(sourceP, 'C'))
        return (!systemP && frontends[eSatipFrontendDVBC].CanAssign(deviceIdP, sourceP)) || frontends[eSatipFrontendDVBC2].CanAssign(deviceIdP, sourceP);
     else if (cSource::IsType(sourceP, 'A'))
        return frontends[eSatipFrontendATSC].CanAssign(deviceIdP, sourceP);
     }
  return false;
}

bool cSatipServer::Matches(int sourceP)
{
  if (IsValidSource(sourceP)) {
     if (cSource::IsType(sourceP, 'S'))
        return GetModulesDVBS2();
     else if (cSource::IsType(sourceP, 'T'))
        return GetModulesDVBT() || GetModulesDVBT2();
     else if (cSource::IsType(sourceP, 'C'))
        return GetModulesDVBC() || GetModulesDVBC2();
     else if (cSource::IsType(sourceP, 'A'))
        return GetModulesATSC();
     }
  return false;
}

void cSatipServer::Attach(int deviceIdP, int sourceP, int frontendP)
{
  // delivery systems of the source, the assigned one first
  int candidates[2] = { -1, -1 };
  if (cSource::IsType(sourceP, 'S'))
     candidates[0] = eSatipFrontendDVBS2;
  else if (cSource::IsType(sourceP, 'T')) {
     candidates[0] = eSatipFrontendDVBT;
     candidates[1] = eSatipFrontendDVBT2;
     }
  else if (cSource::IsType(sourceP, 'C')) {
     candidates[0] = eSatipFrontendDVBC;
     candidates[1] = eSatipFrontendDVBC2;
     }
  else if (cSource::IsType(sourceP, 'A'))
     candidates[0] = eSatipFrontendATSC;
  if (candidates[1] >= 0 && !frontends[candidates[0]].IsAssigned(deviceIdP) && (frontends[candidates[1]].IsAssigned(deviceIdP) || !frontends[candidates[0]].Count())) {
     int c = candidates[0];
     candidates[0] = candidates[1];
     candidates[1] = c;
     }
  for (int k = 0; k < 2; ++k) {
      int i = candidates[k];
      if (i >= 0 && frontends[i].Count() && frontends[i].Attach(deviceIdP, frontendP)) {
         for (int j = 0; j < eSatipFrontendCount; ++j) {
             if (j != i && frontends[j].IsAssigned(deviceIdP))
                frontends[j].Detach(deviceIdP);
             }
         return;
         }
      }
}

void cSatipServer::Detach(int deviceIdP)
{
  for (int i = 0; i < eSatipFrontendCount; ++i) {
      if (frontends[i].IsAssigned(deviceIdP))
         frontends[i].Detach(deviceIdP);
      }
}

int cSatipServer::GetModulesDVBS2(void)
{
  return frontends[eSatipFrontendDVBS2].Count();
}

int cSatipServer::GetModulesDVBT(void)
{
  return frontends[eSatipFrontendDVBT].Count();
}

int cSatipServer::GetModulesDVBT2(void)
{
  return frontends[eSatipFrontendDVBT2].Count();
}

int cSatipServer::GetModulesDVBC(void)
{
  return frontends[eSatipFrontendDVBC].Count();
}

int cSatipServer::GetModulesDVBC2(void)
{
  return frontends[eSatipFrontendDVBC2].Count();
}

int cSatipServer::GetModulesATSC(void)
{
  return frontends[eSatipFrontendATSC].Count();
}

// --- cSatipServers ----------------------------------------------------------

cSatipServer *cSatipServers::Find(cSatipServer *serverP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s->Compare(*serverP) == 0)
         return s;
      }
  return NULL;
}

cSatipServer *cSatipServers::Find(int sourceP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s->Matches(sourceP))
         return s;
      }
  return NULL;
}

cSatipServer *cSatipServers::Assign(int deviceIdP, int sourceP, int transponderP, int systemP, int *frontendP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s->IsActive() && s->Assign(deviceIdP, sourceP, systemP, frontendP))
         return s;
      }
  return NULL;
}

bool cSatipServers::CanAssign(int deviceIdP, int sourceP, int systemP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s->IsActive() && s->CanAssign(deviceIdP, sourceP, systemP))
         return true;
      }
  return false;
}

cSatipServer *cSatipServers::Update(cSatipServer *serverP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s->Compare(*serverP) == 0) {
         s->Update();
         return s;
         }
      }
  return NULL;
}

void cSatipServers::Activate(cSatipServer *serverP, bool onOffP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         s->Activate(onOffP);
         break;
         }
      }
}

void cSatipServers::Attach(cSatipServer *serverP, int deviceIdP, int sourceP, int frontendP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         s->Attach(deviceIdP, sourceP, frontendP);
         break;
         }
      }
}

void cSatipServers::Detach(cSatipServer *serverP, int deviceIdP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         s->Detach(deviceIdP);
         break;
         }
      }
}

bool cSatipServers::IsQuirk(cSatipServer *serverP, int quirkP)
{
  bool result = false;
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         result = s->Quirk(quirkP);
         break;
         }
      }
  return result;
}

bool cSatipServers::HasCI(cSatipServer *serverP)
{
  bool result = false;
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         result = s->HasCI();
         break;
         }
      }
  return result;
}

void cSatipServers::Cleanup(uint64_t intervalMsP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (!intervalMsP || (s->LastSeen() > intervalMsP)) {
         info("Removing server %s (%s %s)", s->Description(), s->Address(), s->Model());
         Del(s);
         }
      }
}

cString cSatipServers::GetSrcAddress(cSatipServer *serverP)
{
  cString address = "";
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         address = s->SrcAddress();
         break;
         }
      }
  return address;
}

cString cSatipServers::GetAddress(cSatipServer *serverP)
{
  cString address = "";
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         address = s->Address();
         break;
         }
      }
  return address;
}

int cSatipServers::GetPort(cSatipServer *serverP)
{
  int port = SATIP_DEFAULT_RTSP_PORT;
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         port = s->Port();
         break;
         }
      }
  return port;
}

cString cSatipServers::GetString(cSatipServer *serverP)
{
  cString list = "";
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         list = cString::sprintf("%s|%s|%s", s->Address(), s->Model(), s->Description());
         break;
         }
      }
  return list;
}

cString cSatipServers::List(void)
{
  cString list = "";
  for (cSatipServer *s = First(); s; s = Next(s))
      if (isempty(s->SrcAddress()))
         list = cString::sprintf("%s%c %s|%s|%s\n", *list, s->IsActive() ? '+' : '-', s->Address(), s->Model(), s->Description());
      else
         list = cString::sprintf("%s%c %s@%s|%s|%s\n", *list, s->IsActive() ? '+' : '-', s->SrcAddress(), s->Address(), s->Model(), s->Description());
  return list;
}

int cSatipServers::NumProvidedSystems(void)
{
  int count = 0;
  for (cSatipServer *s = First(); s; s = Next(s)) {
      // DVB-S2: qpsk, 8psk, 16apsk, 32apsk
      count += s->GetModulesDVBS2() * 4;
      // DVB-T: qpsk, qam16, qam64
      count += s->GetModulesDVBT() * 3;
      // DVB-T2: qpsk, qam16, qam64, qam256
      count += s->GetModulesDVBT2() * 4;
      // DVB-C: qam64, qam128, qam256
      count += s->GetModulesDVBC() * 3;
      // DVB-C2: qam16, qam32, qam64, qam128, qam256
      count += s->GetModulesDVBC2() * 5;
      // ATSC: 8vbs, 16vbs, qam256
      count += s->GetModulesATSC() * 3;
      }
  return count;
}
