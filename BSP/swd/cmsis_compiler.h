/*
 * CMSIS 编译期宏兼容层
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef __CMSIS_COMPILER_H
#define __CMSIS_COMPILER_H

//==============================================================================
// 兼容层：ARM CMSIS-DAP 源码（DAP.h）依赖新版 CMSIS 的 cmsis_compiler.h，
// 本工程使用的是旧版 core_cm3.h（CMSIS 4），这里补齐其使用的编译期宏。
//==============================================================================

#ifndef __STATIC_INLINE
  #define __STATIC_INLINE       static inline
#endif

#ifndef __STATIC_FORCEINLINE
  #define __STATIC_FORCEINLINE  static __inline __attribute__((always_inline))
#endif

#ifndef __INLINE
  #define __INLINE              inline
#endif

#ifndef __WEAK
  #define __WEAK                __attribute__((weak))
#endif

#ifndef __USED
  #define __USED                __attribute__((used))
#endif

#ifndef __NO_RETURN
  #define __NO_RETURN           __attribute__((__noreturn__))
#endif

#ifndef __ALIGNED
  #define __ALIGNED(x)          __attribute__((aligned(x)))
#endif

#ifndef __PACKED
  #define __PACKED              __attribute__((packed))
#endif

#endif /* __CMSIS_COMPILER_H */
