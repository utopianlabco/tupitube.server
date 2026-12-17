###########################################################################
#   Project TupiTube Server                                               #
###########################################################################

module RQonf

class DetectDistro
  def self.getLinuxDistroID
    osReleasePath = "/etc/os-release"
    osReleasePath = "/usr/lib/os-release" unless File.exist?(osReleasePath)

    return nil unless File.exist?(osReleasePath)

    File.foreach(osReleasePath) do |line|
      if line =~ /^ID=(.*)$/
        idValue = $1.strip
        idValue = idValue.gsub(/"/, '')
        return idValue
      end
    end

    nil
  end
end

end
