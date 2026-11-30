/* Unit tests for welled: ACK decision by frame type (patch 0002), TX status rate table (0005). */
#include <stdint.h>
#include "minitest.h"
#include "../src/welled.h"

int process_fc_field(int frame_control, char *rx_or_tx, unsigned long long cookie);
void set_all_rates_invalid(struct hwsim_tx_rate *tx_rate);
extern int loglevel;

TEST(test_ack_decision_by_frame_type)
{
	CHECK(process_fc_field(0x00d4, "rx", 1) == 0, "an ACK is never acked");
	CHECK(process_fc_field(0x0008, "rx", 2) == 1, "data frame may be acked");
	CHECK(process_fc_field(0x0088, "rx", 3) == 1, "QoS data may be acked");
	CHECK(process_fc_field(0x00b0, "rx", 4) == 1, "authentication may be acked");
}

TEST(test_rates_invalid)
{
	struct hwsim_tx_rate r[IEEE80211_MAX_RATES_PER_TX];
	int i, ok = 1;
	memset(r, 0x55, sizeof(r));
	set_all_rates_invalid(r);
	for (i = 0; i < IEEE80211_MAX_RATES_PER_TX; i++)
		ok &= (r[i].idx == -1 && r[i].count == 0);
	CHECK(ok, "all entries idx -1, count 0");
	CHECK(IEEE80211_TX_MAX_RATES == 4, "kernel reads exactly 4 entries (5.7+ max, <= 5.6 min)");
}

int main(void)
{
	loglevel = -1;
	RUN(test_ack_decision_by_frame_type);
	RUN(test_rates_invalid);
	return DONE();
}
