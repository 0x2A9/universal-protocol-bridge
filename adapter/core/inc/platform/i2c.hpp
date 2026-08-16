#ifndef ADAPTER_CORE_INC_PLATFORM_I2C_HPP
#define ADAPTER_CORE_INC_PLATFORM_I2C_HPP

class I2c {
  public:
   explicit I2c(void);
   static I2c *TryInstance(void);

   bool Init(void);

  private:
   static inline I2c *instance_ = nullptr;
};

#endif // ADAPTER_CORE_INC_PLATFORM_I2C_HPP
