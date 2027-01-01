# Homebrew formula for a tap, for example Zanphar/homebrew-tap.
# To install from the tap: brew install Zanphar/tap/weatherunderground
class Weatherunderground < Formula
  desc "Native weather dashboard with live Weather Underground data"
  homepage "https://github.com/Zanphar/WeatherUnderground"
  version "1.1.0"
  license "BSD-3-Clause"

  on_macos do
    url "https://github.com/Zanphar/WeatherUnderground/releases/download/v1.1.0/WeatherUnderground-macos.zip"
    sha256 "a8347c0cf17831259beebb50e773e4c9ddfac54a01f9c498aba6816b82f1e57f"

    def install
      prefix.install "WeatherUnderground.app"
      (bin/"weatherunderground").write <<~EOS
        #!/bin/bash
        exec "#{prefix}/WeatherUnderground.app/Contents/MacOS/WeatherUnderground" "$@"
      EOS
      bin.install "WeatherParseTests" => "weatherunderground-parse-tests"
      bin.install "WeatherLiveCheck" => "weatherunderground-live-check"
    end
  end

  on_linux do
    url "https://github.com/Zanphar/WeatherUnderground/releases/download/v1.1.0/WeatherUnderground-linux.tar.gz"
    sha256 "b1c77920a5883c61704cf694b8b8f92d676017f2726863d3ecbee74a5652428c"

    def install
      bin.install "WeatherUnderground" => "weatherunderground"
      bin.install "WeatherParseTests" => "weatherunderground-parse-tests"
      bin.install "WeatherLiveCheck" => "weatherunderground-live-check"
    end
  end

  test do
    assert_predicate bin/"weatherunderground", :executable?
  end
end
