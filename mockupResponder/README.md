# Overview of nsmMockup responder

A mockup NSM responder is developed for developing nsmd on QEMU. The mockup NSM
responder is based on the work of PLDM mockup responder project. The  mockup
NSM responder includes modified MCTP control and demux daemon, user can create
a emulated MCTP endpoint by providing a json file to modified MCTP control
daemon to expose the emulated MCTP Endpoint to D-Bus.
The mockup NSM responder is a program listening to demux unix socket for
the request from nsmd/nsmtool and returning the respond to nsmd through
modified MCTP demux daemon.

Please refer the NSM design doc for more details.
<https://gitlab-master.nvidia.com/dgx/bmc/docs/-/blob/develop/designs/oem/Nvidia/nsmd.md?ref_type=heads#nsm-endpoint-mockup-responder>

## Arguments details

Mockup will need below CLI arguments:

EID {-e}        Eid to be assigned to the mockup device
DeviceType {-d} Which device mockup will mock
                [possible values: GPU, Switch, PCIeBridge and Baseboard]
                (this field is not case-sensitive)
InstanceId {-i} instanceID of the mock device.
                (default value is 0)

Please refer the help for more details.

## How to run

User can see the required arguments for nsmMockup with the **-h** help option as shown below:

```text
root@bmc:~# nsmMockupResponder -h
Usage: nsmMockupResponder [options]
Options:
 [--verbose] - would enable verbosity
 [--eid <EID>] - assign EID to mockup responder
 [--instanceId <InstanceID>] - assign instanceId to mockup responder [default - 0]
 [--deviceType <DeviceType>] - assign DeviceType to mockup responder [GPU, Switch, PCIeBridge, Baseboard, ERot and MCTPBridge]
 [--failure_cycle] - replay the built-in dump-command failure cycle [default - off]
 [--module_inventory_mode <mode>] - default answer of Get Module Inventory Information (0x18) for every port [default - normal]
 [--no_module_inventory] - do not advertise 0x18 in the Type 1 supported command list
root@bmc:~#

```

For running the nsmMockup user can runn command as shown below.

```text
root@bmc:~# nsmMockupResponder -e 30 -d "gpu" -i 1 -v
<6> start a Mockup Responder EID=30 DeviceType=gpu (0) InstanceID=1
<6> connect to Mockup EID
<6> Rx: 00 1e 7e 10 de 87 89 01 01 01 0b
<3> received NSM request length=11
...........
```

## Module inventory (0x18)

A `PCIeBridge` mockup advertises Get Module Inventory Information (NSM Type 1
command 0x18) and answers it per port from a mode string, so nsmd's module
inventory sensor (`NsmOpticalModuleInventory`, which fills the transceiver
object `<port>/Transceiver`) can be
driven through every decoder and completion-code path without firmware. Responses are built with the libnsm
`encode_get_module_inventory_information_resp` /
`encode_module_inventory_record` helpers. The default mode is `normal`.

| Mode | Device answer |
|---|---|
| `normal` | eight valid records: serial `MT2325FT0<1000+port>`, vendor `NVIDIA`, part number `MMS4X00-NS400`, cable identifier 8 (OSFP) on odd ports / 6 (QSFP-DD) on even ports, date code `230615AB`, FW version `0x16010408`, HW revision `A1`, cable type 2 (optical module) |
| `identifier:<n>` | `normal` with cable identifier `n` (any value, e.g. `200` for out of range) |
| `cabletype:<n>` | `normal` with cable type `n` (any value, e.g. `4` for unplugged or `9` for a reserved value) |
| `copper` | `normal` with cable type 3 (passive copper) and part number `MCP4Y10-N00A` |
| `nocabletype` | `normal` without the cable type record, like firmware released before the record was added (nsmd publishes `MediaType Unknown`) |
| `empty` | `NSM_SUCCESS` with `num_records = 0` (empty cage) |
| `cc80`, `cc02`, `cc03`, `cc04`, `cc05`, `cc7e`, `cc7f` | that completion code with reason code 0: `NSM_ERR_INVALID_STATE_FOR_COMMAND` (the empty-cage answer of firmware released before the record set was finalized), invalid data, invalid data length, not ready, unsupported command code, busy, bus access |
| `legacytags` | the tag keying of firmware released before the record set was finalized (tags 0x01 SN, 0x02 vendor, 0x03 PN, 0x04 identifier, 0x08 date, 0x09 FW, 0x0B HW revision) -> rejected whole by nsmd |
| `truncated` | `num_records` claims 9, three records follow |
| `overrun` | one serial number record whose declared 16 bytes overrun the payload |
| `duplicate` | the serial number record twice |
| `unknown` | `normal` plus an unknown tag 0x20 record (skipped by nsmd) |
| `valid0` | `normal` with the HW revision record `Valid = 0` (counts as absent) |
| `noserial` | tags 0x01..0x07 only (rejected: serial number record missing) |
| `oversized` | `normal` plus one 128-byte record |
| `toomany` | 40 records |
| `dirty` | vendor name with embedded 0x01/0xFF bytes, trailing spaces and NULs (nsmd publishes `NVI?DI?A`) |
| `delayed` | `normal`, sent after the configured delay (3 s default) with the request's tag |
| `silent` | no reply (nsmd times out) |

Knobs are D-Bus methods on `xyz.openbmc_project.NSM.Device` at
`/xyz/openbmc_project/NSM/<eid>` (service `xyz.openbmc_project.NSM.eid_<eid>`):

```
S=xyz.openbmc_project.NSM.eid_61; P=/xyz/openbmc_project/NSM/61; I=xyz.openbmc_project.NSM.Device
busctl call $S $P $I setModuleInventoryMode qs 2 cc02          # port 2 answers ERR_INVALID_DATA
busctl call $S $P $I setModuleInventoryMode qs 0 empty         # port 0 = default for every port
busctl call $S $P $I setModuleInventoryAdvertised b false      # drop 0x18 from Get Supported Command Codes
busctl call $S $P $I setModuleInventoryDelay u 3               # seconds, for the delayed mode
busctl call $S $P $I getModuleInventoryRequestCount q 1        # per-port request counter -> u
busctl call $S $P $I resetModuleInventoryRequestCounts
```

Command-line equivalents at start-up: `--module_inventory_mode <mode>`
(default for every port) and `--no_module_inventory` (not advertised). While
0x18 is not advertised (or on a mock that is not a `PCIeBridge`) a 0x18
request is answered with `ERR_UNSUPPORTED_COMMAND_CODE`, like a device that
does not implement the command. Every request is also logged as
`[MODULE-INVENTORY] port=<n> request=<count> mode=<mode>`. Re-advertising
0x18 takes effect when nsmd re-fetches the command matrix (toggle the MCTP
endpoint offline/online); a per-port mode takes effect on the next request.

## Dump failure cycle (`--failure_cycle`)

The mockup ships with a built-in failure cycle for the five NSM Type-4 dump
commands so developers can walk every device-side failure -> reported status
mapping without modifying real firmware. Responses are built with the same libnsm
`encode_*_resp` helpers a real device uses, so the bytes on the wire are
bit-accurate.

It is off by default. Start the mockup with `--failure_cycle` to enable
it:

```bash
nsmMockupResponder -e 11 -d gpu -i 0 -v --failure_cycle
```

### How it works

- A single **global counter** is shared across all five dump commands
  (`0x40` GetDeviceDiagnostics, `0x50` GetNetworkDeviceDebugInfo, `0x52`
  GetNetworkDeviceLogInfo, `0x51` EraseTrace, `0x59` EraseDebugInfo).
- Each dump the consumer performs consumes **one list entry** (`DumpCycleCase`
  in `mockupResponder.hpp`). Most entries are a **single page**: the device
  answers the fresh request and the dump terminates. Issuing the same NSM raw
  dump command repeatedly therefore walks the whole list, one failure per
  dump.
- After the last entry the counter **wraps** back to the start, so the cycle
  can be re-walked indefinitely without restarting the mockup.
- When the flag is **off**, the handlers return their original happy-path
  responses (unchanged) and the counter is never touched.

Each response is logged at `info` level with a `[MOCK-CYCLE]` tag carrying the
case index, case id, page, completion code, reason code, and the
`AsyncOperationStatus` the design expects nsmd to publish, e.g.:

```text
[MOCK-CYCLE] cmd=GetNetworkDeviceDebugInfo case[3]=CC_NSM_BUSY page=0/1 silent=0 cc=0x7e reason=0x0000 expect=Unavailable
```

### The cycle (in walk order)

| # | Case id | Device response | Expected `AsyncOperationStatus` |
| --- | --- | --- | --- |
| 0 | `SUCCESS` | `cc=NSM_SUCCESS`, single page, END handle | `Success` |
| 1 | `CC_UNSUPPORTED_COMMAND_CODE` | `cc=0x05` | `UnsupportedRequest` |
| 2 | `CC_UNSUPPORTED_MSG_TYPE` | `cc=0x06` | `UnsupportedRequest` |
| 3 | `CC_NSM_BUSY` | `cc=0x7e` | `Unavailable` |
| 4 | `CC_NSM_ERR_NOT_READY` | `cc=0x04` | `Unavailable` |
| 5 | `CC_NSM_ERR_BUS_ACCESS` | `cc=0x7f` | `Unavailable` |
| 6 | `CC_INVALID_STATE_FOR_COMMAND` | `cc=0x80` | `Unavailable` |
| 7 | `CC_INVALID_DATA` | `cc=0x02` | `InvalidArgument` |
| 8 | `CC_INVALID_DATA_LENGTH` | `cc=0x03` | `InvalidArgument` |
| 9 | `CC_INVALID_REQUEST_TYPE` | `cc=0x81` | `InvalidArgument` |
| 10 | `CC_NSM_ACCEPTED` | `cc=0x7d` | `InProgress` |
| 11 | `REASON_ERR_TIMEOUT` | `cc=0x04`, `reason=0x03` | `Timeout` |
| 12 | `REASON_ERR_DOWNSTREAM_TIMEOUT` | `cc=0x04`, `reason=0x04` | `Timeout` |
| 13 | `REASON_ERR_NOT_SUPPORTED` | `cc=0x04`, `reason=0x0a` | `UnsupportedRequest` |
| 14 | `REASON_ERR_NO_BOOT_COMPLETE` | `cc=0x04`, `reason=0x103` | `Unavailable` |
| 15 | `REASON_ERR_UPDATE_IN_PROGRESS` | `cc=0x04`, `reason=0x104` | `Unavailable` |
| 16 | `REASON_ERR_IMAGE_COPY_IN_PROGRESS` | `cc=0x04`, `reason=0x105` | `Unavailable` |
| 17 | `REASON_ERR_FLASH_WEAR_MITIGATION` | `cc=0x04`, `reason=0x107` | `Unavailable` |
| 18 | `REASON_ERR_INVALID_PCI` | `cc=0x04`, `reason=0x01` | `InvalidArgument` |
| 19 | `REASON_ERR_INVALID_RQD` | `cc=0x04`, `reason=0x02` | `InvalidArgument` |
| 20 | `REASON_ERR_INCOMPLETE_COMPONENT_SET` | `cc=0x04`, `reason=0x108` | `InvalidArgument` |
| 21 | `REASON_ERR_I2C_NACK_FROM_DEV_ADDR` | `cc=0x04`, `reason=0x05` | `Unavailable` |
| 22 | `NO_RESPONSE_TIMEOUT` | no MCTP reply | `Timeout` |
| 23 | `CATCHALL_UNMAPPED` | `cc=0x01` (unmapped) | `InternalFailure` |
| 24 | `PROTO_STUCK_HANDLE` | 2 pages: advance, then repeat the request handle | `InternalFailure` |

Reason-code entries use `cc=NSM_ERR_NOT_READY` as a carrier; nsmd's mapper
gives a recognized reason code precedence over `cc` (see
`nsmd/nsmDumpCollection/nsmDumpUtils.cpp`), so the carrier never masks the
reason under test.

`PROTO_STUCK_HANDLE` is the only multi-page entry and only applies to the
iterative commands (`0x40`/`0x50`/`0x52`): page 0 advances the handle so the
BMC recurses, page 1 repeats the request handle so nsmd's stuck-loop guard
trips. The single-shot erase commands (`0x51`/`0x59`) skip this entry (and any
future multi-page entry) so a case is never left half-consumed between two
commands.

### Walking the cycle

Issue the same raw dump command N times (N = list length) and watch the
`[MOCK-CYCLE]` log and the resulting `com.nvidia.Async.Status.Status` value:

```bash
# Start the mock with the cycle enabled.
nsmMockupResponder -e 11 -d gpu -i 0 -v --failure_cycle &

# Each invocation consumes one list entry; repeat to walk the whole cycle.
for i in $(seq 1 25); do
  nsmtool raw -m 11 -d 0x10 0xde 0x80 0x89 0x04 0x50 0x06 0x00 0x00 0x00 0x00 0x00 0x00
done
```

The same applies driving it end-to-end from Redfish: repeat the
`LogService.CollectDiagnosticData` POST and cross-check each task's reported
status against the expected status for that cycle entry.

## Failure cases not exercised by the cycle

A few failure modes cannot be produced from the device side
with a single (or few) page response and are therefore not part of the cycle.
Test them as follows on a simulated platform (QEMU HMC) using `busctl`
directly against `xyz.openbmc_project.NSM`:

- **`WriteFailure`** (BMC failed to write the dump to its fd). Invoke the dump
  D-Bus method with a fd that is read-only or already closed so nsmd's
  `appendBufferToFd` fails:

  ```bash
  # fd 1 (stdout of busctl) is not writable as a dump sink in this context;
  # any read-only / closed fd reproduces the WriteFailure mapping.
  busctl call xyz.openbmc_project.NSM \
    /xyz/openbmc_project/inventory/system/chassis/CX_0/NetworkAdapters/CX_NIC_0 \
    com.nvidia.Dump.DebugInfo GetDebugInfo yh 0 1
  ```

- **`ConflictingOperation`** (a dump/log/erase is already running on the same
  object). Launch two `GetDebugInfo` calls against the same inventory path
  concurrently; the second returns `ConflictingOperation`.

- **`ResourceNotFound`** (target device absent from the inventory mapper).
  Issue the dump against a non-existent `DeviceType=` / inventory path.

- **`NO_END_SENTINEL_RUNAWAY`** (firmware advances `next_record_handle`
  forever without ever returning the END sentinel — the live GPU NetIR bug).
  This needs thousands of iterations and the bmcweb 45-minute task timer, so
  it is impractical to drive through the bounded cycle. Reproduce it by
  temporarily editing `kDumpFailureCycle` to a single `DumpHandleMode::Advance`
  page that never terminates, or run against the affected GPU silicon
  directly.

These BMC-side / transport-class statuses (`WriteFailure`,
`ConflictingOperation`, `ResourceNotFound`, and the generic `NSM_SW_ERROR*`
transport codes other than the timeout exercised by `NO_RESPONSE_TIMEOUT`) are
produced by nsmd / the dump manager, not by device response bytes, which is why
the device-side mockup cycle does not cover them.

## MockupResponder events examples

### genIssuStateChangeEvent / genIssuActivationCycle (NSM Type 6, event ID 2)

`genIssuStateChangeEvent` sends one ISSU State Change Event: `eid`, `ackr`,
`transition` (0 Starting, 1 Ended), `operationId` (nonzero) and the parent
component identities as an array of (classification, identifier, index).
`genIssuActivationCycle` simulates one live activation: Starting now and the
matching Ended after `endedDelaySeconds` (0 = never, so the nsmd safety
timer closes the window). A cycle that cannot send its Starting (no
destination, `operationId` 0, no or more than 49 identities) is rejected as
a whole: no Ended is scheduled and a pending cycle is left as it is. Only
one cycle runs at a time: a new `genIssuActivationCycle` cancels the Ended
of the cycle that is still pending. Overlapping operations are produced
with individual `genIssuStateChangeEvent` calls, one Starting and one Ended
per operation. Both methods send the identities sorted by classification,
identifier and index, each one once, whatever the order of the array. nsmd
opens the activation window of the device for any well-formed Starting.
The identities that are firmware components of the device's RoT chassis
entity-manager entry (the `NSM_RoT_Slot` entries of the `NSM_Chassis` or
`NSM_ChassisRoT` entry that sets `ISSUEnabled`), e.g. the mock GPU parent
(classification 10, identifier 0xC000, index 0), are tracked per component;
nsmd logs the other ones and skips them.

`eid` is the destination of the event: the endpoint nsmd receives events on,
not the EID of the mock. Pass `0` to send to the event receiver nsmd
registered with Set Event Subscription. When the mock and nsmd share one
MCTP interface (loopback), an event addressed to the mock's own EID is
delivered back to the mock; give the interface a second local address and
use that as the destination, so nsmd sees the event with the mock's EID as
its source:

```text
mctp addr add 99 dev lo
busctl call xyz.openbmc_project.NSM.eid_40 /xyz/openbmc_project/NSM/40 xyz.openbmc_project.NSM.Device genIssuActivationCycle yuua\(qqy\) 99 1 30 1 10 49152 0
busctl call xyz.openbmc_project.NSM.eid_40 /xyz/openbmc_project/NSM/40 xyz.openbmc_project.NSM.Device genIssuStateChangeEvent ybyua\(qqy\) 0 true 1 1 1 10 49152 0
```

The mock reports event ID 2 among its supported Type 6 event sources, so
nsmd enables it at discovery.

### Firmware answer knobs (NSM Type 6)

The answers to Query ISSU Subcomponent Information (command 0xA) and Get RoT
State Information (command 0x1) can be changed while the mock runs, through
methods of the same `xyz.openbmc_project.NSM.Device` interface.

| Method | Signature | Effect |
| --- | --- | --- |
| `setIssuSubcomponentInventory` | `a(qyyyqb)y` → `b` | Replace the subcomponent inventory. Each entry is identifier, identifier index, ISSU capability, ISSU compatibility version, digest size (0 to 64) and whether the digest is encoded with its exact length (B = 1) instead of zero padded. The last argument is the number of groups per page, `0` for as many as a 1 KB page holds. An empty array answers Subcomponent Count 0. Returns `false` and keeps the inventory for more than 255 entries or a digest above 64 bytes. |
| `resetIssuSubcomponentInventory` | | Back to the built-in inventory: three subcomponents on two pages. |
| `setIssuSubcomponentFault` | `y` → `b` | `0` none, `1` the request is not answered, `2` Subcomponent Count is one more than the groups sent, `3` the last of several pages is refused (invalid data), `4` the last of several pages repeats the token it was asked for, `5` the command is refused as unsupported and no longer advertised in Get Supported Command Codes. |
| `setFirmwareSlot` | `yyy` | For the slot at the given position (`0` = first) of every Get RoT State Information answer, report this slot ID and this firmware state (for example `10`, Failed ISSU). |
| `clearFirmwareSlots` | | Back to the built-in slots. |

Page n of the inventory is requested with sequence token n and the last
page carries token 0. Digest byte i of the entry at position p is
`0x10 + 3 * p + i` (modulo 256). Entries are sent as given: a repeated
identifier and index, or a capability other than 0 and 1, reaches nsmd,
which rejects that inventory.

nsmd reads the inventory when the endpoint comes online and when an
activation window closes, so re-announce the endpoint (or run an activation
cycle) after changing it.

The built-in answer for a component the mock has no data for carries slot
IDs 0x40 and 0x50; bmcweb lists a protected component through its slot 0,
so give the slots the IDs 0 and 1 to see them on Redfish.

Three entries on one page, then slot 0 Activated and slot 1 Failed ISSU:

```text
busctl call xyz.openbmc_project.NSM.eid_40 /xyz/openbmc_project/NSM/40 xyz.openbmc_project.NSM.Device setIssuSubcomponentInventory 'a(qyyyqb)y' 3 49153 0 1 1 48 true 49153 1 1 1 48 true 49154 0 0 1 32 false 0
busctl call xyz.openbmc_project.NSM.eid_40 /xyz/openbmc_project/NSM/40 xyz.openbmc_project.NSM.Device setFirmwareSlot yyy 0 0 1
busctl call xyz.openbmc_project.NSM.eid_40 /xyz/openbmc_project/NSM/40 xyz.openbmc_project.NSM.Device setFirmwareSlot yyy 1 1 10
```

While the window is open `busctl get-property xyz.openbmc_project.NSM /xyz/openbmc_project/software/<RoTChassisName>/ISSUActivationState com.nvidia.Software.ISSUActivationState ActivationInProgress` reads `true`. nsmd keeps polling the device; only its subcomponent inventory query waits for the window to close.

### genThreasholdEvent

#### Parameters

- **dest**: The destination EID.
- **ackr**: Acknowledgment request flag.
- **port_rcv_errors_threshold**: Port receive errors threshold flag.
- **port_xmit_discard_threshold**: Port transmit discard threshold flag.
- **symbol_ber_threshold**: Symbol bit error rate threshold flag.
- **port_rcv_remote_physical_errors_threshold**: Port receive remote physical errors threshold flag.
- **port_rcv_switch_relay_errors_threshold**: Port receive switch relay errors threshold flag.
- **effective_ber_threshold**: Effective bit error rate threshold flag.
- **estimated_effective_ber_threshold**: Estimated effective bit error rate threshold flag.
- **portNumber**: The port number associated with the event.

#### Usage

```bash
busctl call xyz.openbmc_project.NSM.eid_22 /xyz/openbmc_project/NSM/22 xyz.openbmc_project.NSM.Device genThreasholdEvent ybbbbbbbby 22 1 0 0 1 0 0 0 0 0
busctl call xyz.openbmc_project.NSM.eid_28 /xyz/openbmc_project/NSM/28 xyz.openbmc_project.NSM.Device genThreasholdEvent ybbbbbbbby 28 1 0 0 1 0 0 0 0 0
```
