class Dcf < Formula
  desc "Dyn Configuration Format (DCF) — typed config, schema checker, formatter, and LSP"
  homepage "https://github.com/17robots/dcf"
  version "0.13.1"
  license "MIT"

  on_macos do
    on_arm do
      url "https://github.com/17robots/dcf/releases/download/v#{version}/dcf-#{version}-macos-aarch64.tar.gz"
    end
  end

  on_linux do
    on_intel do
      url "https://github.com/17robots/dcf/releases/download/v#{version}/dcf-#{version}-linux-x86_64.tar.gz"
    end
    on_arm do
      url "https://github.com/17robots/dcf/releases/download/v#{version}/dcf-#{version}-linux-aarch64.tar.gz"
    end
  end

  def install
    bin.install "bin/dcf"
  end

  test do
    assert_match "dcf #{version}", shell_output("#{bin}/dcf version")
  end
end
