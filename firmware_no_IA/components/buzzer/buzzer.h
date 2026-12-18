#pragma once //l'équivalent de #ifndef/#define/#endif mais plus simple à écrire et à lire
#include <stdbool.h>
#include "esp_err.h"

esp_err_t buzzer_init(void);          // configure la broche, buzzer éteint
void      buzzer_turn_on(bool allume); // true = sonne, false = silence
bool      buzzer_is_on(void);     // relit l'état réel de la broche