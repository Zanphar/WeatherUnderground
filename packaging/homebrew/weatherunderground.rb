# Homebrew formula for a tap, for example Zanphar/homebrew-tap.
# To install from the tap: brew install Zanphar/tap/weatherunderground
class Weatherunderground < Formula
  desc "Native weather dashboard with live Weather Underground data"
  homepage "https://github.com/Zanphar/WeatherUnderground"
  version "1.1.0"
  license "BSD-3-Clause"

  on_macos do
    url "https://github.com/Zanphar/WeatherUnderground/releases/download/v1.1.0/WeatherUnderground-macos.zip"
    sha256 "2a5289abfe35df70b399e9faeb56cd69d6ebbbe1a30ec678b5d93501c9073b42"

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
    sha256 "54ddfda3954276b83b99455ca6e5c0ca4571935fe29b130b0bd9a3eaa7bede48"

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
