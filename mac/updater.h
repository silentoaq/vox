#pragma once
#import <Foundation/Foundation.h>

#include <functional>
#include <memory>

struct UpdateStatus {
  NSString* state;
  NSString* version;
  NSString* message;
};

bool launchStagedUpdate();
bool installStagedUpdate();

class Updater {
public:
  using Notify = std::function<void(const UpdateStatus&)>;
  explicit Updater(Notify notify);
  ~Updater();
  Updater(const Updater&) = delete;
  Updater& operator=(const Updater&) = delete;
  void started();

  struct State;

private:
  std::shared_ptr<State> state_;
  NSTimer* timer_ = nil;
  bool checked_ = false;
};
