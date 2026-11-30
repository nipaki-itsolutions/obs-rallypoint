// QR code for the phone-scoring URL (Nayuki QR Code generator, MIT, third_party/qrcodegen).
#pragma once

#include <string>
#include <vector>

namespace rp {

struct QrMatrix {
	int size = 0;                 // modules per side (21..177); 0 if encoding failed
	std::vector<bool> modules;    // row-major, true = dark
	bool dark(int x, int y) const { return x >= 0 && y >= 0 && x < size && y < size && modules[static_cast<std::size_t>(y * size + x)]; }
};

// Medium error correction: still scans from a dock on a glossy screen.
QrMatrix makeQr(const std::string &text);

} // namespace rp
