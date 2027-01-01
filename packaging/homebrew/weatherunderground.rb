# Homebrew formula for a tap, for example Zanphar/homebrew-tap.
# To install from the tap: brew install Zanphar/tap/weatherunderground
class Weatherunderground < Formula
  desc "Native weather dashboard with live Weather Underground data"
  homepage "https://github.com/Zanphar/WeatherUnderground"
  version "1.1.0"
  license "BSD-3-Clause"

  on_macos do
    url "https://github.com/Zanphar/WeatherUnderground/releases/download/v1.1.0/WeatherUnderground-macos.zip"
    sha256 "fdb23a8da2112caac76083c329e3a23bbc7859262d521eb54edd3993ac2a2b60"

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
    sha256 "97c6759fa5cacae9066e6bbb73e7c0c65573d9cde966c2bfac120915f1b6f77a"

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
