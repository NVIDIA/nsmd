sources += [
    'nsmEvent/nsmEventInfo.cpp',
    'nsmEvent/nsmLongRunningEventHandler.cpp',
    'nsmEvent/nsmLongRunningEvent.cpp',
    'nsmEvent/nsmEventLogRecordV2.cpp',
]

include_all_events = get_option('nsm-event-all')
include_event_list = get_option('nsm-event-include')

valid_events = [
    'rediscovery',
    'xid',
    'threshold',
    'reset-required',
    'fabric-manager-state',
    'gpio-state',
    'cper',
    'runtime-ist-complete',
    'event-logger',
]
foreach name : include_event_list
    if not valid_events.contains(name)
        warning('Unknown nsm-event-include: ' + name)
    endif
endforeach

if include_all_events or include_event_list.contains('rediscovery')
    sources += ['nsmEvent/nsmRediscoveryEvent.cpp']
endif
if include_all_events or include_event_list.contains('xid')
    sources += ['nsmEvent/nsmXIDEvent.cpp']
endif
if include_all_events or include_event_list.contains('threshold')
    sources += ['nsmEvent/nsmThresholdEvent.cpp']
endif
if include_all_events or include_event_list.contains('reset-required')
    sources += ['nsmEvent/nsmResetRequiredEvent.cpp']
endif
if include_all_events or include_event_list.contains('fabric-manager-state')
    sources += ['nsmEvent/nsmFabricManagerStateEvent.cpp']
endif
if include_all_events or include_event_list.contains('gpio-state')
    sources += ['nsmEvent/nsmGPIOStateChangeEvent.cpp']
endif
if include_all_events or include_event_list.contains('cper')
    sources += ['nsmEvent/nsmCPEREvent.cpp']
endif
if include_all_events or include_event_list.contains('runtime-ist-complete')
    sources += ['nsmEvent/nsmRuntimeISTCompleteEvent.cpp']
endif
# Enforced Power Limit Changed: always built, as its creation (nsmProcessor.cpp,
# EnforcedPowerLimitEventSupported like CPEREventSupported) and delegation
# (eventTypeHandlers.cpp); subscribed like event IDs 0, 1, 2 (platform
# entity-manager configuration)
sources += ['nsmEvent/nsmEnforcedPowerLimitEvent.cpp']

if include_all_events or include_event_list.contains('event-logger')
    sources += ['nsmEvent/nsmEventLoggerEvent.cpp']
endif

nsmd_headers += ['.', '..', 'nsmEvent']

