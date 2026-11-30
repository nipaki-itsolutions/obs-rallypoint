#include "qr.hpp"

#include <qrcodegen.hpp>

namespace rp {

QrMatrix makeQr(const std::string &text)
{
	QrMatrix m;
	try {
		const auto qr = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
		m.size = qr.getSize();
		m.modules.resize(static_cast<std::size_t>(m.size * m.size));
		for (int y = 0; y < m.size; ++y)
			for (int x = 0; x < m.size; ++x)
				m.modules[static_cast<std::size_t>(y * m.size + x)] = qr.getModule(x, y);
	} catch (...) {
		// Text too long for any QR version: return an empty matrix, the dock shows the URL as text.
		m = QrMatrix{};
	}
	return m;
}

} // namespace rp
