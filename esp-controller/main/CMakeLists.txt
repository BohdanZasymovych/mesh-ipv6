set(SRC_DIRS_LIST ".")
if (CONFIG_CUSTOM_REVOKED_DAC_CHAIN_CHECK)
    list(APPEND SRC_DIRS_LIST "revocation_set")
endif()

idf_component_register(SRC_DIRS          ${SRC_DIRS_LIST}
                       INCLUDE_DIRS      "."
                       PRIV_INCLUDE_DIRS  "." "${ESP_MATTER_PATH}/examples/common/utils"
                       LDFRAGMENTS "linker.lf")

if(CONFIG_SPIFFS_ATTESTATION_TRUST_STORE)
    spiffs_create_partition_image(paa_cert ${CMAKE_SOURCE_DIR}/paa_cert FLASH_IN_PROJECT)
endif()

target_compile_options(${COMPONENT_LIB} PRIVATE "-DCHIP_HAVE_CONFIG_H")

# The team's Thread network (thread.dataset in the repo root, see scripts/dataset.sh) is built in,
# like for the nRF boards: main/thread_autostart.cpp joins it on boot.
set(DATASET_FILE "${CMAKE_SOURCE_DIR}/../thread.dataset")
set(MESH_DATASET_HEX "")
if(EXISTS "${DATASET_FILE}")
    file(READ "${DATASET_FILE}" MESH_DATASET_HEX)
    string(REGEX REPLACE "[ \t\r\n]" "" MESH_DATASET_HEX "${MESH_DATASET_HEX}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${DATASET_FILE}")
else()
    message(WARNING "No thread.dataset: the ESP will not join a network by itself")
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE "MESH_DATASET_HEX=\"${MESH_DATASET_HEX}\"")
