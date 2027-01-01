#include "aprs_app.h"

extern const aprs_leaf_ops_t aprs_rx_ops;
extern const aprs_leaf_ops_t aprs_tx_ops;
extern const aprs_leaf_ops_t aprs_transport_ops;
extern const aprs_leaf_ops_t aprs_edit_ops;
extern const aprs_leaf_ops_t aprs_edit_render_ops;

aprs_leaf_ops_t aprs_ops;

bool APRS_ResidentLeafLoad(uint8_t id)
{
    static const aprs_leaf_ops_t *const leaves[APRS_LEAF_COUNT] = {
        [APRS_LEAF_RX] = &aprs_rx_ops,
        [APRS_LEAF_TX] = &aprs_tx_ops,
        [APRS_LEAF_TRANSPORT] = &aprs_transport_ops,
        [APRS_LEAF_EDIT] = &aprs_edit_ops,
        [APRS_LEAF_EDIT_RENDER] = &aprs_edit_render_ops,
    };
    if (id >= APRS_LEAF_COUNT || !leaves[id])
        return false;
    aprs_ops = *leaves[id];
    memset(&aprs_leaf_state, 0, sizeof aprs_leaf_state);
    return true;
}
