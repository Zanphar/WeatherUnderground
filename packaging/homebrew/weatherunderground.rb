# Homebrew formula for a tap, for example Zanphar/homebrew-tap.
# To install from the tap: brew install Zanphar/tap/weatherunderground
class Weatherunderground < Formula
  desc "Native weather dashboard with live Weather Underground data"
  homepage "https://github.com/Zanphar/WeatherUnderground"
  version "1.1.0"
  license "BSD-3-Clause"

  on_macos do
    url "https://github.com/Zanphar/WeatherUnderground/releases/download/v1.1.0/WeatherUnderground-macos.zip"
    sha256 "0ee9ecb058de255b7aa106ffb6e242de604bdffe4b0408f4fa12dcd2e1525625"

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
    sha256 "928805c41450bc78bf18b2afd2178f8630b0854d4130ce38390f7ea1becf98c9"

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
