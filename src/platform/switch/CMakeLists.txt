# Nintendo Switch packaging: each executable becomes an NRO with libnx's
# default icon (no game art) and a NACP naming the port. Start-up and file
# layout: nx_init.c, docs/switch.md.
# The NACP's version is the build's (GDL_VERSION, docs/updater.md).
set(GDL_NX_VERSION "${GDL_VERSION_CLEAN}")

nx_generate_nacp(gdl.nacp NAME "Legacy Unbound" AUTHOR "Legacy Unbound"
                 VERSION "${GDL_NX_VERSION}")
nx_create_nro(gdl NACP gdl.nacp)

nx_generate_nacp(gdl_smoke.nacp NAME "gdl platform smoke" AUTHOR "gdl-port"
                 VERSION "${GDL_NX_VERSION}")
nx_create_nro(gdl_smoke NACP gdl_smoke.nacp)
