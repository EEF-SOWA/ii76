#include <juce_audio_processors_headless/juce_audio_processors_headless.h>

#include <iostream>
#include <string>

using namespace juce;

static void printUsage()
{
  std::cerr << "Usage: inspect_vst3 <plugin.vst3> [sample_rate] [block_size]\n";
}

int main(int argc, char** argv)
{
  ScopedJuceInitialiser_GUI juceInitialiser;
  if (argc < 2 || argc > 4)
  {
    printUsage();
    return 2;
  }

  const File bundle(File::getCurrentWorkingDirectory().getChildFile(argv[1]).getFullPathName());
  const auto sampleRate = argc >= 3 ? String(argv[2]).getDoubleValue() : 48000.0;
  const auto blockSize = argc >= 4 ? String(argv[3]).getIntValue() : 512;
  if (!bundle.exists())
  {
    std::cerr << "bundle not found: " << bundle.getFullPathName() << "\n";
    return 2;
  }

  AudioPluginFormatManager formatManager;
  formatManager.addFormat(std::make_unique<VST3PluginFormatHeadless>());

  OwnedArray<PluginDescription> descriptions;
  auto* format = formatManager.getFormat(0);
  format->findAllTypesForFile(descriptions, bundle.getFullPathName());
  if (descriptions.isEmpty())
  {
    std::cerr << "no VST3 descriptions found: " << bundle.getFullPathName() << "\n";
    return 1;
  }

  for (const auto* description : descriptions)
  {
    String error;
    auto instance = formatManager.createPluginInstance(*description, sampleRate, blockSize,
                                                        error);
    if (instance == nullptr)
    {
      std::cerr << "failed to instantiate " << description->name << ": " << error << "\n";
      return 1;
    }

    instance->prepareToPlay(sampleRate, blockSize);
    const auto parameters = instance->getParameters();
    std::cout << "plugin=" << description->name << "\n"
              << "format=" << description->pluginFormatName << "\n"
              << "version=" << description->version << "\n"
              << "latency_samples=" << instance->getLatencySamples() << "\n"
              << "parameter_count=" << parameters.size() << "\n";

    for (int index = 0; index < parameters.size(); ++index)
    {
      auto* parameter = parameters[index];
      std::cout << "parameter[" << index << "]"
                << ".name=" << parameter->getName(128)
                << ";label=" << parameter->getLabel()
                << ";default=" << parameter->getDefaultValue()
                << ";value=" << parameter->getValue()
                << ";steps=" << parameter->getNumSteps()
                << ";text0=" << parameter->getText(0.0f, 128)
                << ";text50=" << parameter->getText(0.5f, 128)
                << ";text100=" << parameter->getText(1.0f, 128)
                << "\n";

      if (parameter->getNumSteps() > 1 && parameter->getNumSteps() <= 32)
      {
        const auto steps = parameter->getNumSteps();
        for (int step = 0; step < steps; ++step)
        {
          const auto normalized = static_cast<float>(step) / static_cast<float>(steps - 1);
          std::cout << "parameter[" << index << "].step[" << step << "]="
                    << parameter->getText(normalized, 128) << "\n";
        }
      }

      if (index < 8 && parameter->getNumSteps() > 32)
      {
        for (int step = 0; step <= 10; ++step)
        {
          const auto normalized = static_cast<float>(step) / 10.0f;
          std::cout << "parameter[" << index << "].grid[" << step << "]="
                    << parameter->getText(normalized, 128) << "\n";
        }
      }

      if (const auto* hosted = dynamic_cast<const AudioPluginInstance::HostedParameter*>(parameter))
        std::cout << "parameter[" << index << "].id=" << hosted->getParameterID() << "\n";
    }
  }

  return 0;
}
