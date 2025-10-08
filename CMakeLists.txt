AC_ADD_SCRIPT("${CMAKE_CURRENT_LIST_DIR}/src/HunterPetStorage.cpp")
AC_ADD_SCRIPT("${CMAKE_CURRENT_LIST_DIR}/src/HunterPetStorage_SC.cpp")
AC_ADD_SCRIPT("${CMAKE_CURRENT_LIST_DIR}/src/HunterPetStorage_spell.cpp")  # Add this line
AC_ADD_SCRIPT_LOADER("HunterPetStorage" "${CMAKE_CURRENT_LIST_DIR}/src/loader.h")

AC_ADD_CONFIG_FILE("${CMAKE_CURRENT_LIST_DIR}/conf/hunter_pet_storage.conf.dist")

# --- NEW: install SQL updates so the DB updater can find them ---
install(DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/data/sql/updates/"
        DESTINATION "${CMAKE_INSTALL_PREFIX}/bin/$(CONFIG)/data/sql/updates"
        FILES_MATCHING PATTERN "*.sql")