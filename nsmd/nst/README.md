# NST streaming in nsmd (producer contract v3)

This README describes the change that makes nsmd an NST producer, for
whoever adds a streamed value or a knob later, and for whoever builds or
debugs it. Every behavioral statement carries a pointer
into the code (`file:line` or a function name) or the name of a test. Line
numbers are those of the code head of the series (commit 3caed192, six
code commits listed under "How to review this change"); paths
are relative to the repository root unless they start with `nvidia-tal`.

The reasoning behind each rule is in the NST producer binding design
(kept with the NST program documents, outside this repository); the README
states the rule itself every time.

## Purpose

nsmd already hands every reading to nvidia-tal as a `tal::TelemetryData`
record keyed by a D-Bus triple (object path, interface, property), batched
in `SharedMemoryManager::cacheTALData` and flushed through
`tal::TelemetryAggregator::updateAggregateTelemetry`
(`nsmd/nsmCommon/sharedMemCommon.cpp:31-54`). This change adds exactly
three things to that path:

1. **Two static facts on the record** (`sharedMemCommon.hpp:51-59`): the
   catalog `definition` (which NST sensor this value is) and the device
   `identity` (which device it belongs to). The nvidia-tal NST module
   registers a value at first sight of a record carrying both and owns the
   whole lifecycle; nsmd has no register, promote, online, offline or
   unregister call and never destroys a sensor.
2. **Four GPU power knobs** declared once at creation through
   `tal::TelemetryAggregator::registerKnob`, with a bridge from the module's
   `KnobApply` to nsmd's existing asynchronous setters
   (`nsmd/nst/nstKnobBridge.hpp`).
3. **Device detail** handed to the module once per device after the FRU
   fetch through `tal::TelemetryAggregator::describeDevice`
   (`nsmd/nsmDevice.cpp:816-839`).
4. **Read-out objects**: one `com.nvidia.Telemetry.Nst.Device`
   object per NST device under `/xyz/openbmc_project/telemetry/nst/devices/`,
   served by `xyz.openbmc_project.NSM`, filled from the module's read-out
   API (`nsmd/nst/nstReadout.hpp/.cpp`; section "Read-out objects").
5. **The knob's read-back pushed by the GPU**: the GPU's Enforced Power
   Limit Changed event (NSM Type 3, event ID 0x03) puts the enforced base
   power limit on its control object and hands the
   `gpu::base_power_limit_enforced` record over at once, instead of after
   the next round-robin poll (`nsmd/nsmEvent/nsmEnforcedPowerLimitEvent.hpp/.cpp`;
   section "Knob read-back pushed by the GPU").

Everything else (catalog, URN derivation, registration, rebind, manifest,
libnst, transport, settings, counters) lives in the module (nvidia-tal
`lib/nst/`, its contract in `lib/nst/README.md`); the module serves
nothing on D-Bus, it reports what it registered and nsmd publishes it. nsmd
never includes libnst: its only new headers are nvidia-tal's `<tal.hpp>`,
`<nst/types.hpp>` (through `tal.hpp`), the generated
`<nst/definitions.hpp>` and the phosphor-dbus-interfaces binding
`<com/nvidia/Telemetry/Nst/Device/server.hpp>`.

Build switch: meson option `nst`, default disabled
(`meson_options.txt:14-19`). Everything in this change is behind
`#ifdef ENABLE_NST` or is a defaulted parameter.

## Glossary

| term | meaning here |
|---|---|
| record | one `tal::TelemetryData` as nsmd caches it (`sharedMemCommon.cpp:38-40`); the unit the module sees |
| triple | object path, interface, property of a record: the module's key for a sensor |
| definition | `const tal::nst::Definition*`: a generated catalog constant such as `tal::nst::gpu::power` from nvidia-tal `<nst/definitions.hpp>`; `nullptr` means "not an NST value" |
| identity | the device's POSITION text, `NsmDevice::nstIdentity()` = `utils::getDeviceInstanceName(type, instance)` (`GPU_0`, `CPU_1`), carried on the record as a `std::string_view` (revised 19 Nov 2026 from the MCTP UUID; see "Identity" below); empty means "device not discovered yet" |
| facts | the pair definition + identity |
| first sight | the first record of a triple that carries both facts; the module registers the sensor then |
| anchor | for a knob, the object path whose records carry the identity the knob should bind to (`KnobMeta` third field) |
| knob | a writable value announced over NST; here PowerLimitWatts.SetPoint and Oem.Nvidia.GPUBasePowerWatts.SetPoint, each as a persistent and a one-shot write; keyed on the real D-Bus property of its object whose value the write changes (`Control.Power.Persistency` `PersistentPowerLimit` or `OneShotPowerLimit`), never on a synthetic name |
| setter | nsmd's existing `AsyncSetOperation` handler for a D-Bus PATCH, reused unchanged for a knob, run with its operation's refresh (`AsyncSetOperationInfo`, `nstKnobBridge.hpp` `applyKnob`) |
| detail | `tal::nst::DeviceInfo{id, modelName, serialNumber}`: what the module puts into the manifest's DeviceDetail |
| lifetime rule | the former rule on how long the identity view stays valid; moot since the identity buffer never changes (below) |
| streamed set | the sensors for which `definitionFor` returns a constant (`nstDefinitions.hpp:46-97`) plus the three GPU power-limit values (`nsmProcessor.cpp:2686-2716`) |

## Architecture

```
 entity-manager config          MCTP discovery            NSM polling (sensorManager.cpp)
        |                             |                              |
        v                             v                              v
 NumericSensorFactory::make   NsmDevice::update-        NsmNumericSensorShmem::updateReading
   setNstFacts(definitionFor  DiscoveryIdentifiers        NsmPowerCap::updateMetricOnSharedMemory
   (info, device), device)     flush batch, then          NsmPowerCap::updatePersistencyOnSharedMemory
   [nsmNumericSensorFactory    uuid set, identity              |  record{triple, value, definition,
    .cpp:204-212]              live [nsmDevice.cpp]            |         identity = device->nstIdentity()}
        |                             |                        v
 createPowerCap /             NsmDevice::updateFru-     SharedMemoryManager::cacheTALData
 createGPUPowerLimit          DeviceIntf                 [sharedMemCommon.cpp:31-41]
   registerKnob x2 each        describeDevice(nstIdentity(), |  batch, flushed per poll cycle
   KnobMeta{constant,          {GUID, marketing name,         v
   nstIdentity(), anchor}     serial})                 tal::TelemetryAggregator::updateAggregateTelemetry
   [nsmProcessor.cpp:648-677,  [nsmDevice.cpp:815-838]   [sharedMemCommon.cpp:43-54]
    nsmPowerLimit.cpp:670-698]        |                        |
        |                             |                        |
        +-------------+---------------+------------------------+
                      v
          nvidia-tal NST module (lib/nst): first sight -> register, rebind on
          identity change, hold knob until a record of its anchor carries the
          identity, manifest, libnst transport, settings, counters
                      |
                      |  KnobApply(value, done)  ->  nst::makeApply  ->  loopPost()
                      v                              [nstKnobBridge.hpp makeApply]
          nsmd sd_event loop: applyKnob runs the control's D-Bus PATCH
          operation (the set, reports done(knobStatus(status)), then the
          PowerCap refresh)  [nstKnobBridge.hpp]
```

Thread rule: every call nsmd makes into the module runs on nsmd's loop
thread; the module's worker never calls back into nsmd except through the
poster (`loopPost`, `nstKnobBridge.hpp`), which re-posts onto the
same sd_event loop. The read-out subscription hands the module that same
poster, so `ReadoutPublisher::apply` runs on the loop too. There is no new
thread, mutex or blocking call in nsmd.

## How to review this change

The MR is a series of code commits, blocker first, plus this README;
each commit carries its own test and message (purpose, scenario, change,
`Tested:`):

| commit | subject | what it adds |
|---|---|---|
| dac6b02c | `meson: nst option and the nvidia-tal v3 record guard` | the option, `ENABLE_NST`, the configure-time record check |
| 53a1cacc | `nsmd: carry the NST definition and identity on every nvidia-tal record` | the two record fields, `uuidRef()`, flush before the UUID assignment, `sharedMemCommon_test` |
| f25899f1 | `nsmd: name the NST catalog row of each numeric sensor` | `definitionFor`, `setNstFacts`, the factory call, `nstDefinitions_test` |
| 07129f97 | `nsmd: GPU power-limit records carry their NST facts` | `NsmPowerCap` device, `NST_ROW`, the persistency records |
| 2efc5b14 | `nsmd: declare the GPU power knobs to the NST module` | four `registerKnob` calls, `nstKnobBridge.hpp` |
| 3caed192 | `nsmd: hand the device detail to the NST module after the FRU fetch` | `describeDevice` |
| 3b9e14d3 | `nsmd: key the power knobs on the properties their writes change` | 17 Nov 2026: the four knob keys move from `Control.Power.Cap` `PowerCap` / synthetic `PowerCap.OneShot` to the objects' real `Control.Power.Persistency` `PersistentPowerLimit` / `OneShotPowerLimit` properties; anchors, definitions and setters unchanged |
| (read-out commit) | `nsmd: publish the NST device read-out under telemetry/nst` | device read-out (17 Nov 2026): `ReadoutPublisher` (`nst/nstReadout.hpp/.cpp`), the one subscription at start-up, the ObjectManager, the PDI binding dependency, `nstReadout_test` |
| (identity commit) | `nsmd: key the NST identity on the device position` | decided 19 Nov 2026: `NsmDevice::nstIdentity()` (the position text `GPU_0`, empty before discovery) replaces the MCTP UUID text on every record, in the four `KnobMeta`s and in `describeDevice`; `uuidRef()` removed; `nsmDevice_test` case |

The table below maps each change to its commit and hunks, the test that
pins it and the bench evidence (design repository
`docs/validation/FEED_CONTRACT_HOTSWAP_2026-11-15.md`, suite rows named as
there; MR description "Verification").

| # | change | commit and where | unit test | bench evidence |
|---|---|---|---|---|
| 1 | build option, `ENABLE_NST` define, nvidia-tal dependency, configure-time check that the installed `tal::TelemetryData` has the v3 fields | dac6b02c: `meson_options.txt:14-19`, `meson.build:152-154`, `:382-391`, `:393-410`, `nsmd/meson.build:67-70`, `:253-255` | build itself: configure fails with "nsmd needs a nvidia-tal with the producer contract v3 record" against an old nvidia-tal | Docker CI 484/485 with `-Dnst=enabled`, 483/484 with `disabled` against a nvidia-tal built without NST (MR description) |
| 2 | two trailing defaulted parameters on `cacheTALData`, copied into the record | 53a1cacc: `sharedMemCommon.hpp:44-59`, `sharedMemCommon.cpp:31-41` | `SharedMemoryManager.CacheTALData_NstFactsDefaultToNotStreamed` (`nsmCommon/test/sharedMemCommon_test.cpp:75-103`): defaults are null/empty; given facts land unchanged; the view aliases the caller's buffer | PERF-10/11: 36902 batches, 99.8 % within 1 ms CPU, max 2.1 ms (producer path unchanged in cost) |
| 3 | the sensor rule `definitionFor` (GPU by type and sensor id, SMA by sensor id and board name) | f25899f1: `nsmd/nst/nstDefinitions.hpp:46-97` | `NstDefinitionsTest.*` five cases (`nsmd/nst/test/nstDefinitions_test.cpp:43-104`) | FEED10_clean: 54 sensors on 10 devices registered at first sight; STR-14 URNs identical after nsmd restart |
| 4 | `setNstFacts` on the value objects; the factory sets it once; `NsmNumericSensorShmem` puts the facts on every record | f25899f1: `nsmNumericSensor.hpp:37-40`, `:106-118`, `:232-233`, `:341-346`, `:355-358`; `nsmNumericSensor.cpp:229-236`, `:338-344`; `nsmNumericSensorFactory.cpp:18-20`, `:204-212` | none in nsmd (the first-sight and rebind behavior is nvidia-tal's: `FirstRecordWithDefinitionAndIdentityRegistersAndStreamsItsValue`, `RecordWithEmptyIdentityIsDroppedBeforeLookup`) | same as 3; IDN-01 10/10 |
| 5 | the identity: `NsmDevice::nstIdentity()`, the position text composed once in the constructor, empty until the UUID is set; the flush before the UUID assignment stays as a batch boundary | identity commit: `nsmDevice.hpp` (constructor tail, `nstIdentity()`, `nstIdentityText`), `nsmDevice.cpp` `updateDiscoveryIdentifiers` | `nsmDevice.TestNstIdentityIsThePositionAndSurvivesRediscovery` (`nsmd/test/nsmDevice_test.cpp`): `GPU_0` / `GPU_1` / `CPU_0` differ, undiscovered is empty, a rediscovery with new EID and UUID keeps text and buffer | STR-14 (restart) and the reboot rows BLD-05/CTL-19 were run with the UUID identity; to be re-run with the position identity (IDN-01..06 redo) |
| 6 | GPU base power limit records carry their facts (`PowerCap` enforced and `OneShotPowerLimit` of `/control/<GPU>/Processor_Base_Power_Limit`, the object behind Redfish GPUBasePowerWatts; the persistent request has no row); `NsmPersistentPowerLimit` and `NsmOneShotPowerLimit` learn their object path and device; `NST_ROW` keeps the disabled build free of the constants. 30 Nov 2026: moved here from `NsmPowerCap`, whose records (the GPU power cap, PowerLimitWatts) are plain again | `nsmPowerLimit.cpp` (`NST_ROW`, `updateLimitsOnSharedMemory`, `updateLimitOnSharedMemory`, `createGPUPowerLimit`); `nsmPowerLimit.hpp` | existing `NsmPersistentPowerLimit` tests pass with the defaulted empty `objPath` (`nsmProcessor/test/*`); no new test (Known gaps) | STR-17 (FEED10c): GPU_0 power NST 310.7 W = Redfish 310.672 W = D-Bus 310.672 W; ACT-19: requested one-shot values applied in order |
| 7 | knobs: PowerLimitWatts persistent/one-shot on the GPU inventory object, anchored on itself, keyed on `Control.Power.Persistency` `PersistentPowerLimit` / `OneShotPowerLimit` | 2efc5b14 + the key fix commit: `nsmProcessor.cpp:648-677` | none in nsmd; nvidia-tal `HeldKnobBindsOnFirstRecordOfItsAnchor`, `KnobWithIdentityBindsAtOnce` | ACT rows Ok: PERF-03 p50 11.1 ms, p95 21.3 ms; ACT-22 240/240 |
| 8 | knobs: GPUBasePowerWatts persistent/one-shot on the base power limit control object, anchored on itself (fed since 30 Nov 2026, item 6), keyed on its `Control.Power.Persistency` pair | 2efc5b14 + the key fix commit: `nsmPowerLimit.cpp` `createGPUPowerLimit`, the `registerKnob` block | none in nsmd; nvidia-tal knob tests | ACT-14/17/19/20 (FEED10c): one-shot base power applied, "updatePowerLimit success ... W" in the nsmd journal |
| 9 | knob bridge: status mapping, watts validation and rounding, exception containment, the loop poster | 2efc5b14: `nstKnobBridge.hpp:59-74`, `:79-97`, `:100-110`, `:116-131` | `NstKnobBridgeTest.*` nine cases (`nsmd/nst/test/nstKnobBridge_test.cpp`): status mapping, rounded watts and persistency on the setter call, boundary values, out-of-range refused without a write, unreachable device and timeout reported, a throwing setter contained, the loop post; nvidia-tal `RequestPostsToTheLoopAndNeverAppliesOnTheCaller`, `ApplyThrowingIsFailed` cover the module side | ACT-05/06 Ok after the suite fix (FEED7_fix); ACT-20 12/12 Ok p50 9.2 ms |
| 10 | device detail: `describeDevice(nstIdentity(), {GUID, marketing name, serial})` after a successful FRU fetch, before `setOnline` | 3caed192: `nsmDevice.cpp:31-36`, `:816-839`; order: `updateNsmDevice :663` then `requester/mctp_endpoint_discovery.cpp:1312-1320`, `:1504-1516` | none in nsmd; nvidia-tal `DescribeBeforeFirstBindMakesTheFirstManifestCarryTheDetail`, `GpuSerialHandedOverIsNotSent` | IDN-01 10/10: DeviceDetail.id = Redfish Chassis UUID, model checked (FEED3 onward, FEED10_clean) |
| 11 | read-out objects: one `Telemetry.Nst.Device` per device at `/xyz/openbmc_project/telemetry/nst/devices/<URN, '-' as '_'>` with an ObjectManager at `/xyz/openbmc_project/telemetry/nst`; one subscription with nsmd's poster, bound weakly; six setters with `skipSignal`, one `InterfacesAdded` on creation, one `PropertiesChanged` per update naming the changed properties, nothing when unchanged, `InterfacesRemoved` on withdrawal; PDI binding and nvidia-tal API checked at configure time | read-out commit: `nst/nstReadout.hpp`, `nst/nstReadout.cpp` (`readoutObjectPath`, `State::apply`, `create`, `update`, `callback`), `nsmd.cpp` (`readout().start(loopPost())` after the TAL init), `meson.build` (`has_header`, `cpp.compiles` probes), `nsmd/meson.build` | `NstReadoutPath.*`, `NstReadoutTest.*`, `NstReadoutLifetime.*` (`nsmd/nst/test/nstReadout_test.cpp`, eight cases): path rule; the six values on the NST path; one `PropertiesChanged` naming `DeviceId`, `SensorIds`, `SensorPeriods`, `Knobs`; a period change alone names `SensorPeriods`; unchanged emits nothing; removal deletes; empty URN skipped; two devices, two objects; late post after the publisher is gone dropped | none yet: designed and compile-checked (17 Nov 2026); bench proof is the suite's manifest rows (STR-04, STR-08, IDN-01) read through bmcweb after the hot-swap |

Reading order for a first pass (about 100 minutes): 1 build (what is
compiled when), 2 and 4 (the record), 5 (the one lifetime rule), 3 (the
rule table), 6 to 9 (knobs), 10 (detail), 11 (read-out).

### Risk areas to look at

- **Identity text and its gate.** The view on every cached record points
  into `NsmDevice::nstIdentityText`, written once in the constructor and
  never reassigned; the device object is never destroyed, so the view is
  valid for the life of the process. `nstIdentity()` returns it only once
  `uuid` is set: a value object caches a NaN record at construction (before
  discovery), and that record must stay identity-less so a configured
  position with no part behind it never registers a device. Any new
  NST caller takes the identity from `nstIdentity()`, never from `uuid`.
- **The disabled build.** With `-Dnst=disabled` the record still
  has the two fields (nvidia-tal v3 layout); nsmd fills them with
  `nullptr`/empty through the defaults and `NST_ROW` (`nsmProcessor.cpp:26`,
  `sharedMemCommon.hpp:57-59`). The configure guard at `meson.build:393-410`
  refuses an older nvidia-tal whenever nvidia-tal is a dependency at all,
  NST on or off, so an image cannot mix record layouts.
- **Knob bridge on the loop.** `makeApply` runs the PATCH operation as a detached
  coroutine (`nstKnobBridge.hpp` `makeApply`); a throwing setter is caught and
  reported `Failed` (`applyKnob`), not propagated to the module's worker. The
  module calls Apply only through `loopPost`, so nothing here runs on the
  library thread.
- **Three call sites per device type.** Numeric sensors get their facts in
  one place (the factory); the power-limit values in `NsmPowerCap`; knobs in
  two factories. A new streamed value that does not go through these three
  places is silently "not an NST value" (null definition).

### Invariant to test

| rule | test |
|---|---|
| a caller that passes nothing produces a record with null definition and empty identity; a caller that passes both gets them back unchanged; the identity is a view into the caller's buffer | `SharedMemoryManager.CacheTALData_NstFactsDefaultToNotStreamed` |
| GPU: NSM_Temp id 0 and 2, NSM_Power id 0 and 1, NSM_Energy id 0 map to tavg, tlimit, power, dram_power, energy | `NstDefinitionsTest.GpuRowsByTypeAndId` |
| GPU: unmapped type or unmapped id is not streamed | `NstDefinitionsTest.GpuSensorsOutsideTheRuleAreNotStreamed` |
| SMA (device type 5): NSM_Temp id 17 is gpu_sma::die_temperature when the name contains "GPU_SMA", else processor_module::sma_die_temperature; id 16 external_sma_temperature; id 18 gpu_vr_temperature | `NstDefinitionsTest.SmaRowsBySensorIdAndBoardName` |
| SMA: other ids and other types are not streamed | `NstDefinitionsTest.SmaSensorsOutsideTheRuleAreNotStreamed` |
| GPU: NSM_Voltage id 0 maps to voltage | `NstDefinitionsTest.GpuRowsByTypeAndId` |
| GPU SMA (device role 1): the eight hot-swap controller sensors map to their gpu_sma rows by type and id; an adjacent id or the same id under another type is not streamed | `NstDefinitionsTest.GpuSmaHotSwapControllerRowsByRoleTypeAndId` |
| the hot-swap controller sensors of a board in another role (a baseboard SMA, an IO board SMA) have the same names and ids and are not streamed | `NstDefinitionsTest.HotSwapControllerOfAnotherBoardIsNotAGpuSmaRow` |
| processor module SMA (device role 3): NSM_Temp id 19, 216, 217 map to busbar_temperature, cpu_die_temperature, cpu_soc_temperature; not in another role | `NstDefinitionsTest.ProcessorModuleRowsOfTheSmaRoleBySensorId` |
| the composite total GPU power is processor_module::total_gpu_power for the device kind `hmc_hpm_sma` only | `NstDefinitionsTest.TotalGpuPowerIsTheCompositeOfTheModuleSma` |
| the added rows keep their catalog offsets | `NstDefinitionsTest.AddedRowsKeepTheirCatalogOffsets` |
| the one record of a GPU clock frequency carries its row and the GPU, in megahertz as on D-Bus; no second record; no device or another device type: no row | `NsmCurrClockFreq.Nst*`, `NsmMemCurrClockFreq.Nst*` |
| other device types (NVSwitch, ...) are not streamed | `NstDefinitionsTest.OtherDeviceTypesAreNotStreamed` |
| a record without a row takes the row bound to its object, interface and property and the position of the device; the "no value" marker of a row, another property, another object and another device type carry no row; a row the caller names is kept | `NstRows.BoundRecordTakesItsRowAndTheDevicePosition` |
| a part of a device bound with an identity suffix is a device of its own: its records carry the identity of the device and the suffix, one text per part; no identity while the device has none | `NstRows.PartOfADeviceCarriesItsOwnIdentity` |
| GPU: the reported utilization, memory capacity in use and enforced power limit carry their rows; the value published at creation, the invalid-limit marker, the copy on another object and another device type carry none | `nsmCurrentUtilization.*NstRow*`, `nsmMemCapacityUtil.ReportedUtilizationIsTheNstRowOfTheGpu`, `NsmPowerCapFixture.EnforcedLimit*` |
| GPU: the requested power limits, the remaining lifetime of the power smoothing circuitry and the floor percentage of the profile in effect take their bound rows | `NsmPowerCapFixture.RequestedLimitsAreNstRowsOfTheBoundGpu`, `nsmPowerSmoothing.LifetimeIsAnNstRowOfTheBoundGpu`, `NstRows.ProfileFloorPercentIsAnNstRowOfTheBoundGpu` |
| GPU: the PCIe byte counters, the lanes of the PCIe link and the reset counts take their bound rows; a throttle duration has none | `NsmPciGroup5.ByteCountersAreNstRowsOfTheBoundGpu`, `NstRows.ResetCountsTakeTheirRows` |
| GPU: a flag record (bool) takes its bound row, on or off; the driver flag is a record of the driver software object and a value of the GPU | `NstRows.FlagRecordsTakeTheirRows` |
| GPU: the row remapping and ECC error counts of the memory object and the SRAM ECC error counts take their bound rows; the largest number of the type (not read) and the bank counts carry none | `NstRows.MemoryRecordsOfAGpuTakeTheirRows`, `nsmEccErrorCounts.CountsAreNstRowsOfTheBoundGpu` |
| GPU: each accumulated utilization time is one record, in nanoseconds as on D-Bus, with its row; no second record | `NsmAccumGpuUtilTime.DurationsCarryTheirRowsOnTheOneRecord` |
| GPU: NSM_Power_PeakValue id 0 maps to peak_power; the peak value is handed over only with a row and a reading | `NstDefinitionsTest.GpuPeakPowerRow`, `NstDefinitionsTest.PeakValueIsFedOnlyWithARowAndAReading` |
| GPU: the total module power setting of power smoothing and its floor take their bound rows; the invalid marker carries none | `nsmPowerSmoothing.SettingsAreNstRowsOfTheBoundGpu` |
| NVLink port: each port object is a device of its own (`GPU_0_NVLink_7`); the counters, the VL15 bytes and the error flags take their rows; a counter the port does not mark as supported carries none | `NstRows.NvlinkPortsAreDevicesOfTheirOwn`, `NsmPortBranch2Test.PortMetrics_NstRowsFollowTheSupportedMask` |
| PCIe port: its error counts are records of the processor object and carry the identity of the port (`GPU_0_PCIe_0`); the lanes and the SRAM counts of the same object stay values of the GPU | `NstRows.PciePortSharesTheProcessorObject` |
| `NsmPowerCap` without a device (default) feeds records with no NST facts, as before | existing `nsmProcessor/test/*` constructing `NsmPowerCap` with the old six arguments |
| the read-out path is the NST root + `/devices/` + the URN with every character outside `[A-Za-z0-9]` as `_`; empty for an empty URN | `NstReadoutPath.UrnDashesBecomeUnderscoresUnderTheNstRoot` |
| a read-out creates one object on that path with the six properties and one `InterfacesAdded`, no `PropertiesChanged`; the read-out identity keys the object and is not a property | `NstReadoutTest.DeviceAppearsOnTheNstPathWithItsSixProperties` |
| a read-out that changes several properties emits one `PropertiesChanged` naming exactly those, no per-property signal | `NstReadoutTest.ChangedPropertiesAreOnePropertiesChanged` |
| an unchanged read-out, or a change only in fields the interface does not carry (serial, catalog revision), emits nothing | `NstReadoutTest.UnchangedReadoutEmitsNothing` |
| `removed == true` destroys the object (one `InterfacesRemoved`); a removal for an unpublished device is a no-op | `NstReadoutTest.RemovalDeletesTheObject` |
| a read-out without a URN publishes nothing | `NstReadoutTest.ReadoutWithoutUrnIsSkipped` |
| two devices are two objects on two paths | `NstReadoutTest.TwoDevicesAreTwoObjects` |
| a change delivered after the publisher is destroyed is dropped (weak binding) | `NstReadoutLifetime.ChangePostedAfterThePublisherIsGoneIsDropped` |
| Enforced Power Limit Changed: one record is the spec layout (Data Size 8, metadata 0x05); records decode in order; unknown tags and V = 0 are returned; a short count, trailing bytes, another record width, another event or a truncated message are refused | `EnforcedPowerLimitChangedEvent.*` (`libnsm/test/libnsm_platform_environmental_power_limit_event_test.cpp`) |
| the pushed limit lands on `PowerCap` in watts like the poll; persistency follows the last pending limit; the record is `gpu::base_power_limit_enforced` with the position `GPU_0` | `NsmEnforcedPowerLimitEventTest.EventLandsOnPowerCapInWattsLikeThePoll`, `.PersistencyFollowsThePendingLimitOfTheLastPoll`, `.RecordIsTheEnforcedRowOfTheDevicePosition` |
| a tag 0 record is applied and the batch is flushed; tag 1, unknown tags and V = 0 apply and flush nothing; the latest tag 0 record wins; a malformed event and a gone object leave the object alone; the device dispatches Type 3 / 0x03 to the handler; the handler is created on the base power limit (not a copy limit) and not at all without one | `NsmEnforcedPowerLimitEventTest.*` (`nsmd/nsmEvent/test/nsmEnforcedPowerLimitEvent_test.cpp`) |

### How to run the tests

```
meson setup build -Dnst=enabled -Dshmem=enabled -Dtests=enabled
meson test -C build nstDefinitions_test nstKnobBridge_test nstReadout_test \
    nsmEnforcedPowerLimitEvent_test sharedMemCommon_test \
    libnsm_platform_environmental_power_limit_event_test
```

The option defaults to `auto`: with a nvidia-tal that carries the module
and a phosphor-dbus-interfaces with the Telemetry.Nst interfaces installed,
the feed is on without any flag (this is how CI builds it: the image
carries both); `-Dnst=enabled` turns a missing piece into a configure
error, `-Dnst=disabled` leaves the feed out. Needs a nvidia-tal built with
the module (for `<nst/definitions.hpp>`,
the v3 record and the read-out API) and a phosphor-dbus-interfaces with
`com.nvidia.Telemetry.Nst.Device` (the configure step refuses
older ones, `meson.build` after the record check). `nstReadout_test` runs
on `sdbusplus::SdBusMock`: no bus daemon, no module; `nstKnobBridge_test`
runs a recording setter on the default sd_event loop, no module and no
bus. `nsmd/nst/test` is only added when the option is
enabled (`nsmd/meson.build:253-255`); the test links `tests_deps` like
every other nsmd test directory (`nsmd/nst/test/meson.build`). No D-Bus
connection or device is needed. The full suite with the option disabled is
the proof that the defaulted path compiles against a nvidia-tal without
NST (MR description: 483 of 484, the one failure is the pre-existing
`nsmPowerSmoothingV2_test` on develop).

### Out of scope of this change

The module itself (nvidia-tal !50), the catalog, the NST gateway on the
BMC, the Redfish NST resource and manifests in bmcweb, the D-Bus interface
definitions (PDI !1843 settings, !1923 read-out), the openbmc enable for
vr-nvl-hmc (!76619), and pldmd's CPU producer (!3279).

## Lifecycle

nsmd has no NST state machine. What the module sees over a device's life:

| moment in nsmd | what reaches the module | where |
|---|---|---|
| entity-manager configuration creates the sensors (before MCTP discovery) | numeric sensor value objects hold their definition and a pointer to the device whose `uuid` is still empty; the four knobs are registered with an empty identity and their anchor path | `nsmNumericSensorFactory.cpp:204-212`, `nsmProcessor.cpp:648-677`, `nsmPowerLimit.cpp:670-702` |
| polling before discovery | records with a definition and an **empty** identity: the module drops them before any lookup (nvidia-tal `RecordWithEmptyIdentityIsDroppedBeforeLookup`) | `nsmNumericSensor.cpp:342-344` |
| MCTP discovery assigns the UUID | the pending batch is flushed, then `uuid` is written; from here `nstIdentity()` returns the position text | `nsmDevice.cpp` `updateDiscoveryIdentifiers` |
| FRU fetch succeeds (`updateNsmDevice`, before `setOnline`) | `describeDevice(nstIdentity(), {GUID, marketing name, serial})`; strings are copied by the module | `nsmDevice.cpp:816-839`, call order `:663`, `mctp_endpoint_discovery.cpp:1312-1320` |
| first poll after discovery | the first record of each triple carries both facts: the module registers the sensor (first sight) and binds every knob whose anchor path this record has | module |
| the GPU enforces a new base power limit (a knob write, or any other cause) | Enforced Power Limit Changed event: `PowerCap` set, the `gpu::base_power_limit_enforced` record handed over at once | `nsmEvent/nsmEnforcedPowerLimitEvent.cpp` `handle` |
| device offline | sensors go NaN through the existing path; the record keeps its facts; nothing is unregistered | `NsmDevice::setOffline` unchanged |
| nsmd restart | the whole sequence repeats; identity, triple and definition are the same, so the URN is the same (STR-14) | |
| hardware replaced in the same position (EID or UUID changes) | `updateDiscoveryIdentifiers` flushes, then writes the new UUID; the identity is the position and does not change, so the module keeps every registration and the URN: the new part streams under the old device, its new GUID and serial reach the detail through the next `describeDevice` (test `TestNstIdentityIsThePositionAndSurvivesRediscovery`) | `nsmDevice.cpp` `updateDiscoveryIdentifiers` |
| start-up, after the TAL namespace init | `readout().start(loopPost())`: the ObjectManager at `/xyz/openbmc_project/telemetry/nst` and the one subscription; the module replays the devices it holds (none at a cold start) | `nsmd.cpp`, the block after `initTALNamespace` |
| first sight registers the first sensor of a device | one read-out callback on the loop: the `Telemetry.Nst.Device` object is created at `.../devices/<URN>` with all six properties, one `InterfacesAdded` | `nstReadout.cpp` `State::create` |
| more sensors register, a knob binds, the detail arrives | one coalesced callback per change: setters with `skipSignal`, one `PropertiesChanged` naming what changed | `nstReadout.cpp` `State::update` |
| the module withdraws the device's last registration (module stop; an identity change cannot happen in nsmd any more) | callback with `removed == true`: the object is destroyed, one `InterfacesRemoved`; the rebound device appears again under its URN | `nstReadout.cpp` `State::apply` |

Timestamps: every record of a batch is stamped at the flush
(`sharedMemCommon.cpp:45-49`). Flushes happen after the priority sensors of
each device poll (`sensorManager.cpp:794-799`), in the start-up drain
(`:218-236`) and before a UUID assignment (`nsmDevice.cpp:557`); a
round-robin reading is therefore stamped up to one poll cycle after it was
read, as before this change.

## Errors and recovery

| situation | behavior | where |
|---|---|---|
| older nvidia-tal installed (no `TelemetryData::definition`) | configure error, no binary | `meson.build:393-410` |
| sensor outside the rule | `definitionFor` returns `nullptr`; the record is fed as before, not streamed | `nstDefinitions.hpp:76,93,96` |
| device without a UUID yet (before discovery) | `nstIdentity()` empty; module drops the record before any lookup; knobs stay held; `describeDevice` is not called | `nsmDevice.hpp` `nstIdentity()`, `nsmNumericSensor.cpp` `updateReading`, `nsmProcessor.cpp` `NsmPowerCap::nstIdentity` |
| `getFRU` fails or the command is unsupported | `describeDevice` is **not** called (it sits in the `else` of the failure branch, inside the supported-command block); the module keeps its fallback detail for the device | `nsmDevice.cpp:806-839` |
| knob value negative, NaN or above `uint32_t` range | `done(InvalidValue)` without touching the setter; otherwise rounded to the nearest watt | `nstKnobBridge.hpp` `powerLimitValue`, `makeApply` |
| setter reports `InvalidArgument`, `UnsupportedRequest`, `Timeout`, anything else | `InvalidValue`, `Unsupported`, `Timeout`, `Failed` | `nstKnobBridge.hpp` `knobStatus` |
| setter throws | logged, no refresh; an sdbusplus `InvalidArgument` is reported `InvalidValue`, any other `std::exception` `Failed`, as in `setImpl` | `nstKnobBridge.hpp` `applyKnob` |
| refresh after a knob write throws | not caught in the bridge: it leaves `applyKnob` after the reply and `requester::Coroutine` logs it; the outcome already reported stays (a PATCH, which reports after the refresh, would report `InternalFailure`) | `nstKnobBridge.hpp` `applyKnob`, `common/coroutine.hpp` |
| NST disabled at run time, transport down, module suspended | nothing changes in nsmd: records keep carrying the facts, the module decides | module |
| read-out without a URN (not expected from the module) | warning, nothing published | `nstReadout.cpp` `State::apply` |
| URN of a known identity changes (not expected: the module derives it from the identity) | warning; the object is removed from the old path and created at the new one | `nstReadout.cpp` `State::apply` |
| `start()` before the TAL namespace init (shmem disabled) | the module logs and drops the subscription; no read-out objects (see Known gaps, option interplay) | nvidia-tal `onNstDeviceChanged` |
| a change posted after the publisher is destroyed (process teardown) | the weakly bound callback finds no state and returns | `nstReadout.cpp` `callback` |
| `apply` throws (sdbusplus) | caught and logged; the loop continues | `nstReadout.cpp` `callback`, `apply` |
| older phosphor-dbus-interfaces or nvidia-tal installed | configure error, no binary | `meson.build`, the two probes after the record check |
| Enforced Power Limit Changed event malformed (count, record width, length) | refused with the decoder's code, logged once per state change; the object keeps its value | `nsmEvent/nsmEnforcedPowerLimitEvent.cpp` `handle` |
| the event is lost (best effort) or the GPU firmware does not send it | nothing in nsmd; after a knob write the PATCH operation's refresh has read the enforced limit; any other change is read by the round-robin poll within its period, as before | `nst/nstKnobBridge.hpp` `applyKnob`, `NsmPersistentPowerLimit::handleResponseMsg` |
| the GPU firmware does not support event ID 3 and leaves that bit out of its current sources | the existing subscription check logs "Event ID 3 for Message Type 3 is not supported" once per state change and re-sends the Type 3 mask each poll, as it does for any unsupported ID (such firmware is not supported for NST: Known gaps) | `nsmEventConfig.cpp` `NsmGetEventConfig::update`, `validateEventIds` |

## Producer: sensors

The facts of a numeric sensor are set once by the factory
(`nsmNumericSensorFactory.cpp:204-212`) on the sensor's value object:
`NsmNumericSensorValue::setNstFacts` is a no-op for observers that do not
feed nvidia-tal (`nsmNumericSensor.hpp:113-118`), is forwarded by the
aggregate to every member (`:232-233`, `nsmNumericSensor.cpp:229-236`), and
is stored by `NsmNumericSensorShmem` (`nsmNumericSensor.hpp:341-346`,
`:355-358`), which puts them on every record it caches
(`nsmNumericSensor.cpp:338-344`). The identity is taken from
`device->nstIdentity()` per call (`nsmDevice.hpp`, next to `getUuid()`).

The rule (`definitionFor` in `nstDefinitions.hpp`), inputs: `NsmDevice::getDeviceType()`,
`NumericSensorInfo::type` and `::sensorId`, and for SMAs the entity-manager
name (stopgap, see Known gaps):

| device | NSM type | sensor id | constant |
|---|---|---|---|
| GPU (`NSM_DEV_ID_GPU`) | NSM_Temp | 0 | `gpu::tavg` |
| GPU | NSM_Temp | 2 | `gpu::tlimit` |
| GPU | NSM_Power | 0 | `gpu::power` |
| GPU | NSM_Power | 1 | `gpu::dram_power` |
| GPU | NSM_Energy | 0 | `gpu::energy` |
| SMA (device type 5) | NSM_Temp | 17, name contains `GPU_SMA` | `gpu_sma::die_temperature` |
| SMA | NSM_Temp | 17, otherwise | `processor_module::sma_die_temperature` |
| SMA | NSM_Temp | 16 | `processor_module::external_sma_temperature` |
| SMA | NSM_Temp | 18 | `processor_module::gpu_vr_temperature` |
| GPU | NSM_Voltage | 0 | `gpu::voltage` |
| GPU | NSM_Power_PeakValue | 0 | `gpu::peak_power` |
| GPU SMA (device role 1) | NSM_Temp | 168 | `gpu_sma::hscc_temperature` |
| GPU SMA | NSM_Temp | 192 | `gpu_sma::hsc_temperature` |
| GPU SMA | NSM_Power | 128 | `gpu_sma::hsc_power` |
| GPU SMA | NSM_Power | 192 | `gpu_sma::hscc_power` |
| GPU SMA | NSM_Voltage | 128 | `gpu_sma::hsc_output_voltage` |
| GPU SMA | NSM_Voltage | 192 | `gpu_sma::hsc_input_voltage` |
| GPU SMA | NSM_Voltage | 208 | `gpu_sma::hscc_output_voltage` |
| GPU SMA | NSM_Voltage | 224 | `gpu_sma::hscc_input_voltage` |
| processor module SMA (device role 3) | NSM_Temp | 19 | `processor_module::busbar_temperature` |
| processor module SMA | NSM_Temp | 216 | `processor_module::cpu_die_temperature` |
| processor module SMA | NSM_Temp | 217 | `processor_module::cpu_soc_temperature` |

The rows of the hot-swap controller (HSC) and its companion (HSCC), of the
bus bar and of the CPU temperatures are bound to the NSM device role
(`NsmDevice::getDeviceRole()`), not to the name: a baseboard SMA has
hot-swap controller sensors with the same names and sensor ids.

Three values are not numeric sensors of the factory and get their row where
they are handed to nvidia-tal:

| value | where | constant | how |
|---|---|---|---|
| total GPU power (composite: the sum of the GPU power readings) | `nsmNumericSensorComposite.cpp`, `definitionForComposite` | `processor_module::total_gpu_power` | the composite's own record carries the row and the SMA it was created for; only for the device kind `hmc_hpm_sma`. It is recomputed at each GPU power reading. |
| GPU graphics clock frequency | `NsmCurrClockFreq::updateMetricOnSharedMemory` | `gpu::operating_speed` | the row and the GPU ride on the existing `OperatingSpeed` record, one call for shared memory and the stream. The property is megahertz and the row is hertz: nvidia-tal knows the unit of the property (its `common/dbus_units.json`) and converts the value for the stream (catalog revision 2026.12.21b). Only for a GPU. |
| GPU memory clock frequency | `NsmMemCurrClockFreq::updateMetricOnSharedMemory` | `gpu::dram_operating_speed` | the same on the `MemoryConfiguredSpeedInMhz` record |

None of these rows changes how often a value is read. The temperatures and
powers above are in the group read every polling cycle (150 ms); the
voltages and the two clock frequencies are in the round-robin group (30 s
by default, `rr-refresh-limit`), and the catalog periods say so.

### Values named by object and property

A value that is not a numeric sensor, and whose record is keyed on a D-Bus
interface and property, gets its row from a table in `nst/nstRows.hpp`.
The function that creates the object binds the table to the object path
and the device (`bindGpuRows`, `SharedMemoryManager::bindNstRows`), and a
record of that object that carries no row takes the row of its interface
and property and the position of the device when it is cached. The value
classes are not changed. The record is the one shared memory gets, in the
unit of its D-Bus property: no record is made for the stream. A row may
name the value nsmd publishes for "no value"; a record that holds it
carries no row. A part of a device that is a device of its own in the
stream is bound with an identity suffix. A binding refers to its device
weakly: once the device is gone its rows name no record, and the binding
is dropped when the object path is bound again. A record that takes its
row this way states the period its caller states, none today, so the
read-out shows no period for these values and the catalog period stands.

| table | object | rows |
|---|---|---|
| `gpuPowerCapRows` | processor | `gpu::power_cap_requested_persistent`, `gpu::power_cap_requested_oneshot` (NaN when none) |
| `gpuPowerSmoothingRows` | processor | `gpu::ps_lifetime_remaining` |
| `gpuPowerSmoothingProfileRows` | processor | `gpu::ps_current_tmp_floor_percent` |
| `gpuPcieByteRows` | processor | `gpu::pcie_rx_bytes`, `gpu::pcie_tx_bytes` |
| `gpuPcieLinkRows` | processor | `gpu::pcie_lanes_in_use`, `gpu::pcie_max_lanes` |
| `gpuResetRows` | reset statistics | the seven `gpu::reset_*` counts |
| `gpuMigModeRows`, `gpuEccFlagRows`, `gpuEgmModeRows`, `gpuCcModeRows`, `gpuClockRows`, `gpuPowerSmoothingFlagRows` | processor | the fourteen flags of the modes, their pending values, the clock speed lock, the SRAM ECC threshold and the power smoothing switches |
| `gpuDriverRows` | driver software | `gpu::driver_functional`; "off" also while the driver state is not known |
| `gpuSramEccRows` | processor | `gpu::sram_ecc_correctable_count`, `gpu::sram_ecc_uncorrectable_count` |
| `gpuDramRowRemapRows`, `gpuDramEccRows` | memory (DRAM) | the two `gpu::dram_row_remap_*` and the two `gpu::dram_ecc_*` counts |
| `gpuUtilizationDurationRows` | processor | `gpu::accumulated_gpu_context_util_duration`, `gpu::accumulated_sm_util_duration`; the records stay in nanoseconds and nvidia-tal converts them to the seconds of the rows (its `common/dbus_units.json`) |
| `gpuPowerSmoothingSettingRows` | processor | `gpu::ps_current_tmp_setting`, `gpu::ps_current_tmp_floor_setting` |
| `nvlinkPortRows` | each NVLink port | the 31 rows of the schema `nvlink_port`, identity suffix `_` and the port name (`GPU_0_NVLink_7`); the rows of the counters follow the supported mask of each response (`enableNstRows`) |
| `pciePortRows` | processor | the 9 rows of the schema `pcie_port`, identity suffix `_PCIe_0`: nsmd keys the error counts of the port on the processor object |

Three more GPU values carry their row where they are handed to nvidia-tal,
once the GPU has reported them: the utilization (`NsmCurrentUtilization`,
`gpu::utilization`; the SMUtilization copy has no row), the memory capacity
in use (`NsmMemoryCapacityUtil`, `gpu::memory_capacity_used`, on the memory
object; the copy on the processor object has no row) and the enforced GPU
power limit (`NsmPowerCap`, `gpu::power_cap_enforced`; the invalid-limit
marker has no row).

All of them are read in the round-robin group; nothing changes in how
often a value is read.

Three values had no record before and get one, which shared memory gets
too: the peak power (`NsmNumericSensorShmemPeakValue`, key `PeakValue` on
the sensor object, cached only with a row and a reading) and the two power
smoothing settings above (added to the records `NsmPowerSmoothing` hands
over).

GPU power limits are not numeric sensors. The streamed rows are the GPU
**base** power limit, the control behind Redfish
`Oem.Nvidia.GPUBasePowerWatts` (SetPoint = enforced, the two Requested
fields) and the control the announced knob writes. Its D-Bus object is
`/xyz/openbmc_project/control/<GPU>/Processor_Base_Power_Limit`, polled by
two sensors in `nsmPowerLimit.cpp` (NSM Get Device Mode Settings v2, modes
11 and 12), each of which hands its values to nvidia-tal with the catalog
row and the device identity after a successful response:

| record (interface, property) | constant | where |
|---|---|---|
| `xyz.openbmc_project.Control.Power.Cap`, `PowerCap` (enforced) | `gpu::base_power_limit_enforced` | `NsmPersistentPowerLimit::updateLimitsOnSharedMemory` |
| `...Control.Power.Persistency`, `OneShotPowerLimit` | `gpu::base_power_limit_requested_oneshot` | `NsmOneShotPowerLimit::updateLimitOnSharedMemory` |

`PersistentPowerLimit` of this object stays a plain record: the persistent
knob is Redfish-only, so a row could only show an operator's Redfish write
(catalogue offset 9 removed, reserved in the ledger).

The GPU power cap of the inventory object (`NsmPowerCap`, NSM Get Device
Power Limit, Redfish `PowerLimitWatts`) is a different control. Its
enforced limit and its two requested values are streamed under rows of
their own (`gpu::power_cap_enforced`,
`gpu::power_cap_requested_persistent`,
`gpu::power_cap_requested_oneshot`, "Values named by object and
property" above); `PowerCapEnable` stays a plain record. Until 30 Nov 2026
the base power limit rows were fed from that object under the names
`power_limit_*`; the catalogue renamed two of them to `base_power_limit_*`
(offsets 8 and 10 kept, revision `2026.11.30a-catalogue`), dropped the
persistent request row and the feed moved here. The power cap rows are
named `power_cap_*` (catalog revision 2026.12.22b), so the old names are
not used again.

### Identity: the device position (decided 19 Nov 2026)

The identity nsmd hands to the module, on every record, in every
`KnobMeta` and in `describeDevice`, is the device's position:
`NsmDevice::nstIdentity()` = `utils::getDeviceInstanceName(deviceType,
instanceNumber)`, the text nsmd already uses as `deviceIdentifier`
(`GPU_0` .. `GPU_3`, `CPU_0`, `CPU_1`, `EROT_0` on VR-NVL; a non-reserved
device role is appended as `_R<role>`: `MCTPBRIDGE_0_R1` is GPU SMA 0,
`MCTPBRIDGE_0_R3` the processor-module SMA 0).
Until 18 Nov 2026 it was the MCTP endpoint UUID text (`NsmDevice::uuid`).

Why the position: it is fixed by the platform configuration (the
entity-manager `STATIC:<type>:<instance>:MCTP_EID:<eid>` entries), so the
URN the module hashes from it is identical on every tray and survives
reboot, factory reset, firmware update and a swap of the part in that
position, and it is the same mapping as the Redfish `HGX_GPU_<n>` names.
What identifies the part itself (MCTP UUID, device GUID, serial) belongs in the
DeviceDetail, not in the identity. The module needs no change: it hashes
any identity text into `DeviceURN.device_id` and digests non-UUID text
into the knob locator. Open with the NST team: confirming tray plus URN
as the listener's key.

Two rules follow. The text is composed once in the constructor and never
reassigned, so the `std::string_view` on a cached record is valid for the
life of the process (the former lifetime rule is moot; the flush in
`updateDiscoveryIdentifiers` stays as the boundary between the records of
the outgoing and the incoming endpoint). And `nstIdentity()` is empty
until MCTP discovery has set `uuid`: the module reads an empty identity
as "not discovered yet" (record dropped, knob held, detail refused), and a
configured position with no part behind it must not become a device.
Pinned by `nsmDevice.TestNstIdentityIsThePositionAndSurvivesRediscovery`.

### Period: the loop the sensor is polled in

The third fact on a record is how often nsmd updates the value
(`tal::TelemetryData::periodMs`, milliseconds). It is the period of the
loop the sensor is polled in, `nsm::nst::periodMs()` in
`nstDefinitions.hpp`:

| polled in | period | build option |
|---|---|---|
| the priority loop (entity-manager `Priority` true) | every polling cycle | `sensor-polling-time` |
| the round-robin loop | at most once per refresh limit | `rr-refresh-limit` |

Both are nsmd build options, so the period follows the image; nothing
else needs to be kept in step. It is a nominal value: a cycle that
overruns and a round-robin queue that is not served in time make the real
gap longer, never shorter. A longer period could be asked for later, a
shorter one cannot be met.

An aggregated sensor is read when its aggregator is, so the aggregator's
loop decides, not the sensor's own `Priority`. When a later priority
sensor moves an aggregator to the priority loop, the factory tells the
sensors already in it their new period
(`NumericSensorFactory::makeAggregatorAndAddSensor`,
`NsmNumericAggregator::setNstPeriod`); the module then reports the latest
one. The two GPU power limit rows are polled round-robin and state the
refresh limit; the GPU's change event can deliver the enforced limit
sooner.

Three values do not pass the numeric sensor factory and state their
period where they are handed over. The records of the two GPU
clock frequencies state the loop their sensor was added to
(`NsmCurrClockFreq`, `NsmMemCurrClockFreq`; round-robin on VR-NVL). The
total GPU power states the polling cycle: its members are read in the
priority loop, so the sum is complete once per cycle, although it is
handed over at each member's reading.

The module reports the periods in the device read-out
(`DeviceReadout::sensorPeriodsMs`) and never sends them. The read-out
publisher puts them on the device object as `SensorPeriods`, one (sensor
id, period) pair per sensor, so a Redfish layer can show the period nsmd
states in place of the catalog default. It also writes them to the journal
once per device and once per change:

```text
NST read-out: device GPU_0 sensor periods (id:ms) 1:150 2:150 8:30000
```

## Producer: knobs

A control object declares each catalog knob with one `nst::registerKnob`
call at creation (`nstKnobBridge.hpp`), next to the registration of its D-Bus
PATCH with the AsyncOperationManager:
`nst::registerKnob(objPath, interface, property, meta, operation, toValue)`.
Key = a real D-Bus triple of that object (the property whose value the knob's
write changes; the module never reads it, the triple names the knob in the
module's D-Bus read-out), meta =
`KnobMeta{&constant, device.nstIdentity(), anchorPath}`, operation = the
control's PATCH `AsyncSetOperationInfo`, toValue = the `nst::KnobValue` that
turns the knob's number into the value the operation's handler takes
(`nst::powerLimitValue(persistent)` for the power limits). `registerKnob`
builds the module's Apply (`nst::makeApply`) and post (`nst::loopPost()`).
Both power-limit objects carry `xyz.openbmc_project.Control.Power.Persistency`
with `PersistentPowerLimit` (what a persistent write lands in) and
`OneShotPowerLimit` (what a one-shot write lands in), so the knobs are keyed
on those two properties. Both objects' pairs are also fed as records
(`NsmPowerCap::updatePersistencyOnSharedMemory` for the inventory object,
the two base power limit sensors for the control object); a knob key may
equal a record key: the module keeps knobs (`knobRegs_`) and telemetry
registrations (`registry_`) in separate maps and lists them separately in
the read-out (nvidia-tal `nst_module.cpp` `deviceViews`).

| constant | key (object, interface, property) | anchor | write | where |
|---|---|---|---|---|
| `gpu::knobs::base_power_limit_oneshot` | `/xyz/openbmc_project/control/<GPU>/Processor_Base_Power_Limit`, `Control.Power.Persistency`, `OneShotPowerLimit` | the same control object (fed by `NsmOneShotPowerLimit`) | one-shot | `nsmPowerLimit.cpp` `createGPUPowerLimit`, the block after the `AsyncSetOperation` is added |

30 Nov 2026: the persistent GPUBasePowerWatts write and both PowerLimitWatts (GPU power cap) writes are Redfish-only and were removed from the catalogue; nsmd registers no knob for them.

The identity is usually empty at registration (entity-manager configuration
runs before MCTP discovery): the module holds the knob until the first
record of the anchor path carries the identity. Which knobs are announced
over NST is the catalog's `announce` flag (module side). Bind latency is
bounded by the anchor's poll cadence: `NsmPowerCap` and the two base power
limit sensors are added with `priority = false`, so round-robin, seconds
to tens of seconds after discovery.

The bridge (`nstKnobBridge.hpp`) holds no state beyond one static
`tal::LoopPoster` on the default sd_event loop (`loopPost`). `makeApply`
converts the knob's number with the knob's `KnobValue` (a refused number is
`InvalidValue`, with no write; `powerLimitValue` refuses a negative, NaN or
above-`uint32_t` number and rounds to the nearest watt), then runs `applyKnob`
as a detached coroutine, which runs the control's D-Bus PATCH operation, the
`AsyncSetOperationInfo` the control registers with the AsyncOperationManager
(for the base power limit: handler `NsmPersistentPowerLimit::setPowerLimit`,
sensor `NsmPersistentPowerLimit`): the handler with the converted value, then
the refresh of the sensor when the device is online. The refresh sets
`PowerCap` and caches the `gpu::base_power_limit_enforced` record as after a
PATCH, handed over at the next poll flush. A handler that throws is reported
to the requester as in the AsyncOperationManager's `setImpl`: an sdbusplus
`InvalidArgument` is `InvalidValue`, any other `std::exception` `Failed`, and
there is no refresh.

The knob differs from a D-Bus PATCH in when it reports: the outcome is mapped
from `AsyncOperationStatusType` to `tal::nst::KnobStatus` and reported right
after the handler, so the reply does not wait for the refresh. The refresh has
no handler in the bridge: an exception from it leaves `applyKnob` after the
reply (`requester::Coroutine` logs and keeps it), so the reported outcome stays
as it was. A PATCH reports after the refresh (`setImpl`), so the same throwing
refresh makes the PATCH result `InternalFailure`.

## Knob read-back pushed by the GPU

`Ok` from the knob means the GPU accepted the write, not what it enforces
now. The enforced value is `gpu::base_power_limit_enforced`, the `PowerCap`
record of the base power limit control object, fed by
`NsmPersistentPowerLimit` after each round-robin poll (catalogue period
30 s) and after each knob write, by the PATCH operation's refresh (section
"Producer: knobs"). The GPU also pushes it (OOB PLC "GPU Enforced Power Limit Change
Notification"): NSM Type 3 event 0x03, Enforced Power Limit
Changed, whenever its enforced limit changes, evaluated every 20 ms. The
event reports the latest value (intermediate values may be coalesced), is
best effort and asks for no acknowledgement.

Event data (`libnsm/platform-environmental.h`,
`decode_nsm_enforced_power_limit_changed_event`): a Telemetry count
(NvU16), then that many aggregate sample records of the NSM Base
Specification, each tag + validity/length (V = 1, B = 0, Length = 2) + the
enforced limit in milliwatts (NvU32), little-endian. Tag 0 is GPU Base
Power, tag 1 Total GPU Power; tags are defined for this event ID only.

The event is not tied to NST: it updates the D-Bus `PowerCap` on any
build; NST only adds the catalog row and identity to the record.

| piece | where | built |
|---|---|---|
| subscription: event ID 3 in the GPU's Type 3 sources, one mask with Reset Required, XID, CPER, set like them | `features/devices/gpu.hpp` `EventConfigPlatformEnvironment.SubscribedEventIDs` `[0, 1, 2, 3]` | always (GPUs of `gpuFeatures()`) |
| routing: Type 3 event 0x03 delegated to the device's dispatcher | `eventTypeHandlers.cpp`, `EventType3Handler` | always |
| handler: one `NsmEnforcedPowerLimitEvent` per GPU on its base power limit control object, holding the poll sensor weakly; enabled like the CPER event (`CPEREventSupported`) | `EnforcedPowerLimitEventSupported` in `features/devices/gpu.hpp` `ProcessorAttributes`, read in `nsmProcessor.cpp` after `GPUBasePowerLimitSupported`; `createNsmEnforcedPowerLimitEvent` (`nsmEvent/nsmEnforcedPowerLimitEvent.cpp`) | always; created when the flag is true and the GPU has the base power limit object |
| decode, select, apply, flush | `nsmEvent/nsmEnforcedPowerLimitEvent.cpp` `NsmEnforcedPowerLimitEvent::handle` | always |
| the value on the object | `NsmPersistentPowerLimit::onEnforcedLimitEvent` | always |
| the NST row and identity on the record | `updateLimitsOnSharedMemory` (`NST_ROW`, `nstIdentity()`) | with `nst` |

`handle` decodes the event, takes the latest valid tag 0 record and calls
`onEnforcedLimitEvent`, which sets `PowerCap` with the poll's conversion
(`enforcedWatts`: milliwatts / 1000, `INVALID_POWER_LIMIT` as 0, shared with
`handleResponseMsg` so poll and event never disagree), re-derives
`Persistency` against the pending limit the last poll read (unchanged when
none is pending), and caches the `PowerCap` record through
`updateLimitsOnSharedMemory` with the row and the identity. `handle` then
calls `updateAggregateTelemetryOnTAL()`: the batch end makes the module
dispatch at once rather than after the next priority-sensor flush.
Tag 1 and unknown tags have no catalog row and are skipped, as are records
with V = 0; nothing is flushed then. A malformed event is refused with the
decoder's code and logged once per state change (`StateChangeLogger`).
Applied and skipped records are logged at `debug`. The poll is
unchanged and stays the safety net for a lost event: it corrects the value
within its period.

The record goes through the D-Bus property, as every nsmd record does (the
value is read from `powerLimitsIntf->powerCap()`), so Redfish
`GPUBasePowerWatts.SetPoint` shows the pushed value too; NST and D-Bus never
disagree. A GPU not subscribed to event ID 3 (a device outside
`gpuFeatures()` whose Type 3 configuration leaves it out) sends no event and
nothing changes: the handler stays idle and the poll alone updates the
value, as before. Without `EnforcedPowerLimitEventSupported` no handler is
created; an event the GPU still sends is then logged by the dispatcher ("No
NsmEvent found") and the poll alone updates the value.

## Device detail

After a successful `getFRU` in `updateFruDeviceIntf`, and only when the
device already has its UUID, nsmd calls
`describeDevice(nstIdentity(), DeviceInfo{DEVICE_GUID, MARKETING_NAME, SERIAL_NUMBER})`
(`nsmDevice.cpp:816-839`; property ids `libnsm/platform-environmental.h:170-179`).
`updateFruDeviceIntf` runs from `updateNsmDevice` (`:663`), which discovery
awaits before `setOnline` (`mctp_endpoint_discovery.cpp:1312-1320`,
`:1504-1516`), so the first manifest carries the detail. `id` is the device
GUID (the Redfish Chassis UUID), `modelName` the marketing name; the serial
is handed over but the module does not send it for GPUs (two GPUs on a
module share it; nvidia-tal `GpuSerialHandedOverIsNotSent`). A property the
device did not report is passed as an empty view; the module keeps its
current value for empty fields.

## Read-out objects

What a reader sees: for every device the NST module holds a registration
for, nsmd serves one object implementing
`com.nvidia.Telemetry.Nst.Device` under its own bus name
`xyz.openbmc_project.NSM`, at

```
/xyz/openbmc_project/telemetry/nst/devices/<DeviceUUIDv8 with '-' as '_'>
```

for example
`/xyz/openbmc_project/telemetry/nst/devices/0000164a_0100_8000_8000_0000000a1b2c`,
with an ObjectManager at `/xyz/openbmc_project/telemetry/nst`
(`readoutObjectPath`, `nstReadout.cpp`). bmcweb finds the objects through
the object mapper by interface (any service, any path) and composes the
Redfish SensorManifest and KnobManifest from them and the static catalog;
the owning service names the producer, there is no `Producer` property. The
module itself serves nothing on D-Bus.

Why this path (decided 17 Nov 2026): the rule is the same for
every producer (pldmd publishes its CPUs exactly so), it needs no mapping
from the read-out identity to an inventory object, and a device can never
be missing from the read-out because of how its inventory objects are
named or when they appear. The read-out identity (the position text on
nsmd's records, `GPU_0`) is used for logging only. An Association from the object
to the device's inventory object is a possible later addition, not part
of this change. The ObjectManager makes the mapper learn of objects
created after nsmd acquired its name, which is every one of them: a
device's object appears at its first registration, after discovery.

Properties (PDI `com/nvidia/Telemetry/Nst/Device.interface.yaml`, from
`tal::nst::DeviceReadout`):

| property | from | meaning |
|---|---|---|
| `SchemaId` (uint32) | `schemaId` | the catalog device schema the device is an instance of |
| `DeviceUUIDv8` (string) | `deviceUuidv8` | the device URN as UUID text, exactly as readings and the wire manifest carry it; the key of the SensorManifest Devices block and of the object path |
| `DeviceId` (string) | `deviceId` | the device identifier as its Redfish resource shows it (the Chassis UUID), carried on the wire as DeviceDetail.id |
| `SensorIds` (array[int32]) | `sensorIds` | the wire sensor ids the device streams now |
| `SensorPeriods` (array[struct[int32,uint32]]) | `sensorIds`, `sensorPeriodsMs` | one pair per sensor id: the id and how often nsmd updates it, in milliseconds (0: not stated, the catalog default applies) |
| `Knobs` (array[struct[string,uint32]]) | `knobs` | announced knobs: NST knob type as the specification spells it (e.g. `GPUPower`), locator index (4294967295 when omitted); the catalog knob name is not carried, the catalog on the image maps a knob type of a schema to its name |

The read-out's `identity` (the device position text nsmd registered the
device under, `NsmDevice::nstIdentity()`, e.g. `GPU_0`) keys the published
objects and has no property: the URN already identifies the device to a
reader, and the Redfish views do not show the producer's key. The
read-out's `serialNumber` and `catalogueRevision` have no property and are
not published (field audit, 17 Nov 2026).

The one-callback rule: `ReadoutPublisher::start` subscribes once with
`tal::TelemetryAggregator::onNstDeviceChanged(callback(), loopPost())`,
the same poster the knobs use, so `apply` always runs on nsmd's loop,
never under a module lock, never on the module's worker. The module
coalesces per device: a device appearing is one callback with complete
lists; on subscribe the current devices are replayed; `removed == true`
when the last registration is withdrawn. `apply` serves objects and emits
signals only; it makes no D-Bus call, no call into the module, and never
blocks. The callback holds the publisher's state weakly, so a change the
module posts during teardown finds nothing and returns.

Signals: creation sets the six properties with `skipSignal` on an
`object_t` constructed with `defer_emit`, then one `emit_object_added`
(InterfacesAdded). An update sets each changed property with `skipSignal`
and sends one `org.freedesktop.DBus.Properties.PropertiesChanged` naming
them (`emitPropertiesChanged`); nothing when nothing changed. Removal
destroys the `object_t` (InterfacesRemoved). `apply` returns a
`ReadoutChange` (kind and the changed names) so the test pins exactly this.

Dependencies: the generated binding of phosphor-dbus-interfaces
`com.nvidia.Telemetry.Nst.Device` (PDI !1923) and the nvidia-tal
read-out API (`nstDevices`, `nstDevice`, `onNstDeviceChanged`,
`nst::DeviceReadout`). Both are checked when `nst` is enabled
(`meson.build`: `has_header` of the binding, `cpp.compiles` of the API);
with the option disabled neither is required.

## The participant object

Besides the read-out objects, nsmd serves one object implementing
`com.nvidia.Telemetry.Nst.Participant` at

```
/xyz/openbmc_project/telemetry/nst/participant
```

(`nstParticipant.cpp`), under the same ObjectManager. It is the one
interface every NST participant on a Manager has, the BMC gateway included,
so bmcweb finds all of them through the object mapper by this interface
alone and composes one Status view, with no service name or path of ours in
its code. Five properties, all read-only: `Name` (`nsmd`) and `Role`
(`Producer`) are constant, set once at construction and never signalled;
`State`, `Reason` and `Connected` move. The object is on the bus as soon as
nsmd owns its bus name, before the TAL namespace init creates the module
(`State` `Stopped`, `Reason` `LibraryNotReady`), so a participant is never
invisible to the mapper. `State`, `Reason` and `Connected` then follow the
nvidia-tal module's participant read-out
(`tal::TelemetryAggregator::nstParticipant`, `onNstParticipantChanged`;
the derivation table is in nvidia-tal `lib/nst/README.md`, "Participant
read-out"). Three states: `Stopped` with the `Reason` (`Disabled`,
`SettingsNotRead`, `LibraryNotReady`); `Running` while sending (`Connected`
true), also while the module retries by itself after send failures
(`Connected` false, `Reason` stays `None`); `Failed` on a stored transport
or destination the producer cannot use (`TransportNotAllowed`,
`InvalidConfiguration`) or a library that is gone (`LibraryLost`).
`IngressUnavailable` is the gateway's reason; a producer never reports it
and the mapping carries it only to stay exhaustive. A change is one
`PropertiesChanged` naming exactly what moved, the enumerations as their
full dotted strings; an unchanged read-out is silent; a bus that refuses
the signal never lets an exception out of the change callback.

There is no method on the interface. The settings object stays the only
configuration contract: the module acts on the stored settings when they
change, and the outcome shows in these properties. Nothing in this path
blocks nsmd's loop: no D-Bus call, no wait on the module (hard rule of
4 Nov 2026).

Needs the `com/nvidia/Telemetry/Nst/Participant/server.hpp` binding of
phosphor-dbus-interfaces (checked in the top-level `meson.build`).
## Adding a value to the stream

1. The value must reach nvidia-tal through `cacheTALData` with a stable
   triple. Known exception: `nsmd/nsmGPM/nsmGpmOem.cpp` writes through
   `nv::shmem::AggregationService::updateTelemetry` directly and cannot be
   streamed without a change there.
2. The catalog must have a row (nvidia-tal `catalogue/src/devices/<schema>.json`);
   the build generates `tal::nst::<schema>::<sensor>`. No constant, no build.
3. A rule must name the row from what nsmd knows at creation: numeric
   sensors extend `definitionFor` (`nstDefinitions.hpp:46-97`); another
   source passes its constant where it calls `cacheTALData`, with
   `device->nstIdentity()` as the identity (pattern: `nsmProcessor.cpp:2686-2688`;
   use `NST_ROW(&constant)` if the file is compiled without the option).
   Do not key on entity-manager names (the one documented stopgap is marked
   in `nstDefinitions.hpp:41-44`).
   A value whose record is keyed on a D-Bus interface and property of a GPU
   object needs no change in its class: add one line to the table of that
   object in `nst/nstRows.hpp` (or a new table, bound with `bindGpuRows` at
   the end of the function that creates the object). A value in another
   unit than its row is handed over as it is: nvidia-tal converts a
   property listed in its `common/dbus_units.json`; nsmd makes no second
   record.
4. One test case in `nsmd/nst/test/nstDefinitions_test.cpp` for a new rule
   row.

Adding a knob:

1. The catalog must have the knob (nvidia-tal, `tal::nst::<schema>::knobs::<name>`).
2. The control must register its D-Bus PATCH with the AsyncOperationManager as
   an `AsyncSetOperationInfo` (handler, sensor to refresh, device); keep it in
   a variable.
3. One `nst::registerKnob(objPath, interface, property, meta, operation,
   toValue)` call next to that registration (pattern: `createGPUPowerLimit`,
   `nsmPowerLimit.cpp`). The key must be a real D-Bus property of that object
   (the one the knob's write changes), and the anchor must be an object path
   that is fed with the device's identity. `toValue` is an existing converter
   (`nst::powerLimitValue`) or a new `nst::KnobValue` beside it in
   `nstKnobBridge.hpp` when the handler takes another value.
4. The knob then gets the PATCH's write, its read-back and the outcome
   mapping; no other code is needed.

## Known gaps

- **SMA board schema by name (stopgap).** `gpu_sma` versus
  `processor_module` is decided by whether the entity-manager name contains
  `GPU_SMA` (`definitionFor`, the die temperature row), because the NSM fields
  do not tell the two boards apart on VR-NVL. To be replaced when the
  entity-manager definition carries the catalog device type.
- **Total GPU power arrives at every GPU power reading.** The sum is
  recomputed and handed over whenever one GPU reports, so the stream
  carries as many values per polling cycle as there are GPUs (four on
  VR-NVL), each a complete sum; the catalog period (150ms) is the polling
  cycle and is informative.
- **Total GPU power on one processor module.** The sum covers every GPU
  nsmd manages and is streamed as a row of the processor module whose SMA
  serves the zone chassis; the catalog has no tray-level device.
- **Two nsmd unit tests are still to be written** (covered today on the
  bench: STR-14, STR-17, IDN-01; consumer side in nvidia-tal). They
  are not in this series because an unexecuted test must not enter CI; the
  plans below are sized for one CI slot each. (The knob bridge plan became
  `nstKnobBridge_test`; plan 2 of the earlier list,
  the identity across `updateDiscoveryIdentifiers`, is now
  `nsmDevice.TestNstIdentityIsThePositionAndSurvivesRediscovery`.)
  1. `nsmd/test/nsmDeviceBranch2_test.cpp` (existing `MockNsmDevice`;
     mock `getFRU` to fill `InventoryProperties` with DEVICE_GUID,
     MARKETING_NAME, SERIAL_NUMBER; intercept `describeDevice` through a
     test seam in nvidia-tal or a link-time stub): `updateFruDeviceIntf`
     with a UUID calls `describeDevice` once with identity = the position
     text (`GPU_0`), id = GUID, modelName = marketing name, serialNumber =
     serial; with an empty UUID it is not called; with `getFRU` failing it
     is not called; a missing MARKETING_NAME yields an empty `modelName`
     view.
  2. `nsmd/nsmProcessor/test/nsmProcessorBranch2_test.cpp` (existing
     `NsmPersistentPowerLimit` construction; `NVIDIA_SHMEM` build):
     construct with a `MockNsmDevice` whose UUID is set and a non-empty
     `objPath`, call `updateLimitsOnSharedMemory`, assert one record with
     `PowerCap` carrying `&gpu::base_power_limit_enforced` and the identity
     equal to the device position text (`GPU_0`); the same for
     `NsmOneShotPowerLimit` and `OneShotPowerLimit`;
     construct with an empty `objPath` and assert no record is cached.
- **Option interplay.** With `-Dnst=enabled` and `-Dshmem=disabled`
  the knobs and `describeDevice` compile in but no record is fed
  (`NsmNumericSensorShmem` and the flushes are under `NVIDIA_SHMEM`), so no
  knob would ever bind. Nothing in meson refuses the combination; on VR it
  does not occur (shmem is enabled).
- **GPM values** are not streamable (item 1 above).
- **Enforced Power Limit Changed**.
  NST/Max LPS requires GPU firmware that supports Type 3 event ID 3;
  nsmd subscribes it like event IDs 0, 1, 2 (`SubscribedEventIDs`
  `[0, 1, 2, 3]`). Firmware without the event is not supported (see the
  failure table). The event payload version
  is TBD in the specification; the decoder, like every libnsm event
  decoder, does not check it (structural checks only). Tag 1 (Total GPU Power) has no catalog
  row and is not applied.
- **Read-out bench proof pending.** `nstReadout_test` covers the publisher
  on a mocked bus; the end-to-end check (objects under
  `/xyz/openbmc_project/telemetry/nst/devices`, bmcweb manifests composed
  from them: suite STR-04, STR-08, IDN-01) waits for the nvidia-tal API,
  PDI !1923 and bmcweb !12048 to land together on the bench.
- **Knob bind latency** is bounded by the round-robin cadence of the
  anchor sensors (above); a priority anchor would shorten it.
- **Position text carries the device role when it is not reserved.**
  `getDeviceInstanceName` is type plus instance; on VR-NVL the two SMA
  entries `STATIC:261:0` and `STATIC:773:0` (type 5, roles 1 and 3, both
  instance 0) would both read `MCTPBRIDGE_0`. The constructor therefore
  appends `_R<role>` for a non-reserved role: `MCTPBRIDGE_0_R1` (GPU SMA 0)
  and `MCTPBRIDGE_0_R3` (processor-module SMA 0) are two devices with two
  URNs (19 Nov 2026). GPUs and CPUs (role 0) keep the plain `GPU_n` /
  `CPU_n` text.
