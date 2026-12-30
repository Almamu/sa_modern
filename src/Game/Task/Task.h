#pragma once

#include "../Core/TypeCheck.h"
#include "../Core/dma.h"
#include <stddef.h>
#include <type_traits>

class CEvent;
class CPed;

class CTask {
public:
  // MakeAbortable's priorities: the DWARF has this anonymous enum in CTask
  // (Task.h:195), as Android's Task.h has it
  enum {
    ABORT_PRIORITY_LEISURE,
    ABORT_PRIORITY_URGENT,
    ABORT_PRIORITY_IMMEDIATE
  };

protected:
  CTask *m_pParent;

public:
  CTask();
  virtual ~CTask();
  static void *operator new(size_t nSize);
  static void operator delete(void *pVoid);
  virtual CTask *Clone() const = 0;
  void SetParent(CTask *pParent) { m_pParent = pParent; }
  CTask *GetParent() const { return m_pParent; }
  virtual CTask *GetSubTask() const = 0;
  virtual bool IsSimpleTask() const = 0;
  virtual int GetTaskType() const = 0;
  virtual void StopTimer(const CEvent *pEvent) {}
  virtual bool MakeAbortable(CPed *, const int, const CEvent *) = 0;
  static bool IsTaskPtr(const void *pData);
  static bool8 IsGoToTask(const CTask *pTask);
};

class CTaskSimple : public CTask {
public:
  CTaskSimple();
  ~CTaskSimple() override;
  CTask *GetSubTask() const override { return nullptr; }
  bool IsSimpleTask() const override { return true; }
  virtual bool ProcessPed(CPed *) = 0;
  virtual bool SetPedPosition(CPed *pPed) { return false; }
};

class CTaskComplex : public CTask {
protected:
  CTask *m_pSubTask;

public:
  CTaskComplex();
  ~CTaskComplex() override;
  virtual void SetSubTask(CTask *pSubTask);
  CTask *GetSubTask() const override { return m_pSubTask; }
  bool IsSimpleTask() const override { return false; }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return m_pSubTask->MakeAbortable(pPed, iPriority, pEvent);
  }
  virtual CTask *CreateNextSubTask(CPed *) = 0;
  virtual CTask *CreateFirstSubTask(CPed *) = 0;
  virtual CTask *ControlSubTask(CPed *) = 0;
};

// The task as the class its type says it is (#6074), for the cast after a test
// of GetTaskType (or where the caller knows which task it holds, such as the
// one it made): T is a task class. A debug build tests that a simple task is
// asked for as a simple one and a complex task as a complex one
// (Core/TypeCheck.h). real name unknown: named for what it returns (was a
// (CTask... *) cast at each use)
template <class T> T *AsTask(CTask *pTask) {
  static_assert(std::is_base_of_v<CTask, T>, "AsTask returns a task");
  constexpr bool bSimple = std::is_base_of_v<CTaskSimple, T>;
  constexpr bool bComplex = std::is_base_of_v<CTaskComplex, T>;
  GTASA_TYPE_ASSERT(pTask == nullptr || !(bSimple || bComplex) ||
                    pTask->IsSimpleTask() == bSimple);
  return static_cast<T *>(pTask);
}
template <class T> const T *AsTask(const CTask *pTask) {
  static_assert(std::is_base_of_v<CTask, T>, "AsTask returns a task");
  constexpr bool bSimple = std::is_base_of_v<CTaskSimple, T>;
  constexpr bool bComplex = std::is_base_of_v<CTaskComplex, T>;
  GTASA_TYPE_ASSERT(pTask == nullptr || !(bSimple || bComplex) ||
                    pTask->IsSimpleTask() == bSimple);
  return static_cast<const T *>(pTask);
}
