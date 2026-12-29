// Finds the game's own GameInputCreate with VISE's import table reader (MIT, letilav0/VISE).
#include <vise/game_input_pad.hpp>
void* find_game_input_create_fn(uint64_t image_base) {
    return vise::core::game_input_detail::find_game_input_create(image_base);
}
