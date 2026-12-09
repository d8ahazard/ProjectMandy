// Original immutable action-reply outbox. Retrying a commit never reruns an action.
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <utility>

namespace mandy {
enum class UiCommit { Reply,Status,WardrobeResult,FeatureResult };
class ReplyOutbox {
public:
    using Writer=std::function<bool(UiCommit,const std::string&)>;
    explicit ReplyOutbox(Writer writer):writer_(std::move(writer)){}
    bool publish_reply(std::string payload){if(reply_)return false;reply_=std::move(payload);attempt(UiCommit::Reply,reply_);return true;}
    void publish_status(std::string payload){status_=std::move(payload);attempt(UiCommit::Status,status_);}
    bool publish_wardrobe_result(std::string payload){if(wardrobe_)return false;wardrobe_=std::move(payload);attempt(UiCommit::WardrobeResult,wardrobe_);return true;}
    bool publish_feature_result(std::string payload){if(feature_)return false;feature_=std::move(payload);attempt(UiCommit::FeatureResult,feature_);return true;}
    void flush(){attempt(UiCommit::Reply,reply_);attempt(UiCommit::WardrobeResult,wardrobe_);attempt(UiCommit::FeatureResult,feature_);attempt(UiCommit::Status,status_);}
    bool reply_pending()const{return reply_.has_value();}
    bool wardrobe_pending()const{return wardrobe_.has_value();}
    bool feature_pending()const{return feature_.has_value();}
    unsigned pending()const{return static_cast<unsigned>(reply_.has_value())+static_cast<unsigned>(status_.has_value())+static_cast<unsigned>(wardrobe_.has_value())+static_cast<unsigned>(feature_.has_value());}
private:
    Writer writer_;std::optional<std::string> reply_,status_,wardrobe_,feature_;
    void attempt(UiCommit kind,std::optional<std::string>& payload){if(!payload||!writer_)return;try{if(writer_(kind,*payload))payload.reset();}catch(...){/* Preserve exact data for the next commit attempt. */}}
};
}
