file(READ ${IN} body)
file(WRITE ${OUT} "#pragma once\nstatic const uint32_t ${VAR}[] = ${body};\n")
