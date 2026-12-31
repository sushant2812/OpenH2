/* H2C: upstream's port/platform headers in place of the XDK's, but with the XDK's names where they show in a C++ name
   or a data symbol, so that clang objects built without the SDK link with vc71 objects, the layer and rewrite.py's
   plan as objects built with the XDK do. Each upstream struct, union or enum tag below is renamed to the XDK's tag
   (the typedef names are already the XDK's): a type's tag is what C++ mangling writes. The device tables are the
   XDK's data names. Included by port_overrides.h, before any port header. Found by comparing every object's names
   with the XDK build's (2026-12-31). */
#define port_content_find_data              _XCONTENT_FIND_DATA
#define port_d3dpixelshaderdef              _D3DPixelShaderDef
#define port_d3dprimitivetype               _D3DPRIMITIVETYPE
#define port_d3drenderstatetype             _D3DRENDERSTATETYPE
#define port_d3dtexturestagestatetype       _D3DTEXTURESTAGESTATETYPE
#define port_d3dvblankdata                  _D3DVBLANKDATA
#define port_dsmixbins                      _DSMIXBINS
#define port_dsmixbinvolumepair             _DSMIXBINVOLUMEPAIR
#define port_dsstreamdesc                   _DSSTREAMDESC
#define port_fd_set                         fd_set
#define port_filetime                       _FILETIME
#define port_in_addr                        in_addr
#define port_input_feedback                 _XINPUT_FEEDBACK
#define port_signature                      XCALCSIG_SIGNATURE
#define port_xboxadpcmwaveformat            xbox_adpcmwaveformat_tag
#define port_xhv_local_talker_status        _XHV_LOCAL_TALKER_STATUS
#define port_xhv_runtime_params             _XHV_RUNTIME_PARAMS
#define port_xhv_sr_item                    _XHV_SR_ITEM
#define port_xhv_voice_communicator_status  _XHV_VOICE_COMMUNICATOR_STATUS
#define port_xhv_voice_mask                 _XHV_VOICE_MASK
#define port_xmediapacket                   _XMEDIAPACKET
#define port_xnaddr                         XNADDR
#define port_xnkey                          XNKEY
#define port_xnkid                          XNKID
#define port_xonline_accepted_gameinvite    _XONLINE_ACCEPTED_GAMEINVITE
#define port_xonline_friend                 _XONLINE_FRIEND
#define port_xonline_presence               _XONLINE_PRESENCE
#define port_xonline_stat_proc              _XONLINE_STAT_PROC
#define port_xonline_stat_spec              _XONLINE_STAT_SPEC
#define port_xonline_team                   _XONLINE_TEAM
#define port_xonline_team_member            _XONLINE_TEAM_MEMBER
#define port_xonline_team_properties        _XONLINE_TEAM_PROPERTIES
#define port_xonline_user                   _XONLINE_USER

#define port_xdevice_gamepad                XDEVICE_TYPE_GAMEPAD_TABLE
#define port_xdevice_memory_unit            XDEVICE_TYPE_MEMORY_UNIT_TABLE
#define port_xdevice_voice_microphone       XDEVICE_TYPE_VOICE_MICROPHONE_TABLE
#define port_xdevice_voice_headphone        XDEVICE_TYPE_VOICE_HEADPHONE_TABLE
