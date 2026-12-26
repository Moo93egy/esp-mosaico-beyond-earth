# game/ holds the simulation, the eras and the scenes. It came from the Cardputer Zero version of the game.
idf_component_register(
    SRCS "main.c" "mv_view.c" "mv_ui.c" "mv_scene.c" "mv_art.c"
         "game/be_sim.c" "game/be_rival.c" "game/be_age.c" "game/be_era.c" "game/be_art.c" "game/be_paint.c" "game/be_scene.c"
         "game/be_world.c" "game/be_town.c" "game/be_colony.c" "game/be_title.c"
    INCLUDE_DIRS "." "game"
    PRIV_REQUIRES esp_iris esp_mosaico_app_recovery esp_timer nvs_flash
)
