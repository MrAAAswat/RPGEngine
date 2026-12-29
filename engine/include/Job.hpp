#pragma once
#include <string>

// A program that was started and is asked now and then whether it has ended.
class Job {
public:
    virtual ~Job() = default;
    virtual bool Done() = 0;
    // Once it is done:
    virtual int Code() const = 0;
    virtual std::string Output() const = 0;   // what it wrote to stdout
    virtual std::string Errors() const = 0;   // and to stderr
};
