// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
// NSURLSession HTTPS for the live check on macOS. Matches src/platform_macos.mm.
#import <Foundation/Foundation.h>

#include <string>

#include "http.h"

HttpResult http_get(const std::string& url) {
    HttpResult result;
    @autoreleasepool {
        NSString* nsurl = [NSString stringWithUTF8String:url.c_str()];
        NSURL* u = nsurl ? [NSURL URLWithString:nsurl] : nil;
        if (!u) {
            result.error = "Invalid request URL.";
            return result;
        }
        NSMutableURLRequest* req = [NSMutableURLRequest requestWithURL:u
                                                           cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                                       timeoutInterval:16.0];
        [req setValue:@"Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15"
  forHTTPHeaderField:@"User-Agent"];
        [req setValue:@"https://www.wunderground.com/" forHTTPHeaderField:@"Referer"];
        [req setValue:@"application/json, text/html;q=0.9, */*;q=0.8" forHTTPHeaderField:@"Accept"];

        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block NSData* data = nil;
        __block NSURLResponse* response = nil;
        __block NSError* error = nil;
        NSURLSessionDataTask* task = [[NSURLSession sharedSession]
            dataTaskWithRequest:req
              completionHandler:^(NSData* d, NSURLResponse* r, NSError* e) {
                  data = d;
                  response = r;
                  error = e;
                  dispatch_semaphore_signal(sem);
              }];
        [task resume];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(22 * NSEC_PER_SEC)));

        if (error) {
            const char* msg = error.localizedDescription.UTF8String;
            result.error = msg ? msg : "Network request failed.";
        } else if (!response) {
            result.error = "The request timed out.";
        } else {
            NSHTTPURLResponse* http = (NSHTTPURLResponse*)response;
            result.status = (long)http.statusCode;
            if (data.length > 0) {
                result.body.assign((const char*)data.bytes, (std::size_t)data.length);
            }
        }
    }
    return result;
}
