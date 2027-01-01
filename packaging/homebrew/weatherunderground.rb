# Homebrew formula for a tap, for example Zanphar/homebrew-tap.
# To install from the tap: brew install Zanphar/tap/weatherunderground
class Weatherunderground < Formula
  desc "Native weather dashboard with live Weather Underground data"
  homepage "https://github.com/Zanphar/WeatherUnderground"
  version "1.1.0"
  license "BSD-3-Clause"

  on_macos do
    url "https://github.com/Zanphar/WeatherUnderground/releases/download/v1.1.0/WeatherUnderground-macos.zip"
    sha256 "c2226329a83381dd5da66a63ebd8f9e1968eabf7a8949b938351674c7801c7c3"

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
    sha256 "b5329d3ebfb5b08ac2f411b58df5047c37c17375f2b77432c5c1d0f7046394d8"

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
