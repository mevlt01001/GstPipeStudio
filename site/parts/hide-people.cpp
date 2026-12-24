// what GstPipeStudio wrote for it, shortened
for (const auto& o : gps_found) {
    if (o.label == std::string("person")) {
        …
        for (int gps_y = gps_top1; gps_y < gps_bottom1; ++gps_y) {
            uint8_t* gps_row = frame.row(0, gps_y);
            for (int gps_x = gps_left1; gps_x < gps_right1; ++gps_x) {
                uint8_t* p = gps_row + gps_x * frame.pixelStride(0);
                p[gps_r] = gps_sat(0);
                p[gps_g] = gps_sat(0);
                p[gps_b] = gps_sat(0);
