/*
 * Copyright (C) 2026 pdnguyen of HCMC University of Technology VNU-HCM
 */

/* LamiaAtrium release
 * Source Code License Grant: The authors hereby grant to Licensee
 * personal permission to use and modify the Licensed Source Code
 * for the sole purpose of studying while attending the course CO2018.
 */

/*
 * PAGING based Memory Management
 * Memory management unit mm/mm.c
 */

#include "mm64.h"
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>

#if defined(MM64)

#define PAGING64_TBL_ENTRIES 512 /* 2^9 entries per level (4096 bytes/table) */

/*
 * init_pte - Initialize PTE entry
 */
int init_pte(addr_t *pte,
             int pre,    // present
             addr_t fpn,    // FPN
             int drt,    // dirty
             int swp,    // swap
             int swptyp, // swap type
             addr_t swpoff) // swap offset
{
  (void)drt;
  if (pte == NULL)
    return -1;

  if (pre != 0) {
    if (swp == 0) { // Non swap ~ page online
      if (fpn == 0)
        return -1;  // Invalid setting

      /* Valid setting with FPN */
      SETBIT(*pte, PAGING_PTE_PRESENT_MASK);
      CLRBIT(*pte, PAGING_PTE_SWAPPED_MASK);
      CLRBIT(*pte, PAGING_PTE_DIRTY_MASK);

      SETVAL(*pte, fpn, PAGING_PTE_FPN_MASK, PAGING_PTE_FPN_LOBIT);
    }
    else
    { // page swapped
      SETBIT(*pte, PAGING_PTE_PRESENT_MASK);
      SETBIT(*pte, PAGING_PTE_SWAPPED_MASK);
      CLRBIT(*pte, PAGING_PTE_DIRTY_MASK);

      SETVAL(*pte, swptyp, PAGING_PTE_SWPTYP_MASK, PAGING_PTE_SWPTYP_LOBIT);
      SETVAL(*pte, swpoff, PAGING_PTE_SWPOFF_MASK, PAGING_PTE_SWPOFF_LOBIT);
    }
  }

  return 0;
}


/*
 * get_pd_from_address - Parse virtual address to 5 page directory level indices
 * @addr  : virtual address
 * @pgd   : page global directory index (bits 56..48)
 * @p4d   : page level 4 directory index (bits 47..39)
 * @pud   : page upper directory index (bits 38..30)
 * @pmd   : page middle directory index (bits 29..21)
 * @pt    : page table index (bits 20..12)
 */
int get_pd_from_address(addr_t addr, addr_t* pgd, addr_t* p4d, addr_t* pud, addr_t* pmd, addr_t* pt)
{
	if (pgd == NULL || p4d == NULL || pud == NULL || pmd == NULL || pt == NULL)
		return -1;

	/* Extract 9-bit directory indices for all 5 paging levels */
	*pgd = (addr & PAGING64_ADDR_PGD_MASK) >> PAGING64_ADDR_PGD_LOBIT;
	*p4d = (addr & PAGING64_ADDR_P4D_MASK) >> PAGING64_ADDR_P4D_LOBIT;
	*pud = (addr & PAGING64_ADDR_PUD_MASK) >> PAGING64_ADDR_PUD_LOBIT;
	*pmd = (addr & PAGING64_ADDR_PMD_MASK) >> PAGING64_ADDR_PMD_LOBIT;
	*pt  = (addr & PAGING64_ADDR_PT_MASK)  >> PAGING64_ADDR_PT_LOBIT;

	return 0;
}

/*
 * get_pd_from_pagenum - Parse page number to 5 page directory level indices
 * @pgn   : page number
 * @pgd   : page global directory index
 * @p4d   : page level 4 directory index
 * @pud   : page upper directory index
 * @pmd   : page middle directory index
 * @pt    : page table index
 */
int get_pd_from_pagenum(addr_t pgn, addr_t* pgd, addr_t* p4d, addr_t* pud, addr_t* pmd, addr_t* pt)
{
	/* Shift page number into virtual address bit positions [56..12] */
	return get_pd_from_address(pgn << PAGING64_ADDR_PT_SHIFT,
                         pgd,p4d,pud,pmd,pt);
}

/*
 * walk_pgtbl - Walk 5-level page table (PGD -> P4D -> PUD -> PMD -> PT)
 * @mm    : process memory mapping struct
 * @pgn   : virtual page number
 * @alloc : non-zero to allocate missing intermediate/leaf tables on demand
 * @ret   : pointer to leaf PTE (&pt_tbl[pt]), or NULL if unmapped / OOM
 */
static addr_t *walk_pgtbl(struct mm_struct *mm, addr_t pgn, int alloc)
{
  addr_t pgd = 0, p4d = 0, pud = 0, pmd = 0, pt = 0;
  addr_t *p4d_tbl, *pud_tbl, *pmd_tbl, *pt_tbl;

  if (mm == NULL || mm->pgd == NULL)
    return NULL;

  get_pd_from_pagenum(pgn, &pgd, &p4d, &pud, &pmd, &pt);

  /* Level 5 -> Level 4: PGD -> P4D */
  p4d_tbl = (addr_t *)(uintptr_t)mm->pgd[pgd];
  if (p4d_tbl == NULL)
  {
    if (!alloc)
      return NULL;
    p4d_tbl = calloc(PAGING64_TBL_ENTRIES, sizeof(addr_t));
    if (p4d_tbl == NULL)
      return NULL;
    mm->pgd[pgd] = (addr_t)(uintptr_t)p4d_tbl;
  }

  /* Level 4 -> Level 3: P4D -> PUD */
  pud_tbl = (addr_t *)(uintptr_t)p4d_tbl[p4d];
  if (pud_tbl == NULL)
  {
    if (!alloc)
      return NULL;
    pud_tbl = calloc(PAGING64_TBL_ENTRIES, sizeof(addr_t));
    if (pud_tbl == NULL)
      return NULL;
    p4d_tbl[p4d] = (addr_t)(uintptr_t)pud_tbl;
  }

  /* Level 3 -> Level 2: PUD -> PMD */
  pmd_tbl = (addr_t *)(uintptr_t)pud_tbl[pud];
  if (pmd_tbl == NULL)
  {
    if (!alloc)
      return NULL;
    pmd_tbl = calloc(PAGING64_TBL_ENTRIES, sizeof(addr_t));
    if (pmd_tbl == NULL)
      return NULL;
    pud_tbl[pud] = (addr_t)(uintptr_t)pmd_tbl;
  }

  /* Level 2 -> Level 1: PMD -> PT */
  pt_tbl = (addr_t *)(uintptr_t)pmd_tbl[pmd];
  if (pt_tbl == NULL)
  {
    if (!alloc)
      return NULL;
    pt_tbl = calloc(PAGING64_TBL_ENTRIES, sizeof(addr_t));
    if (pt_tbl == NULL)
      return NULL;
    pmd_tbl[pmd] = (addr_t)(uintptr_t)pt_tbl;
  }

  if (alloc)
  {
    mm->p4d = p4d_tbl;
    mm->pud = pud_tbl;
    mm->pmd = pmd_tbl;
    mm->pt = pt_tbl;
  }

  return &pt_tbl[pt];
}


/*
 * pte_set_swap - Set PTE entry for swapped page
 * @caller : caller process
 * @pgn    : target page number
 * @swptyp : swap type
 * @swpoff : swap offset
 */
int pte_set_swap(struct pcb_t *caller, addr_t pgn, int swptyp, addr_t swpoff)
{
  struct mm_struct *mm;
  addr_t *pte = NULL;

  if (caller == NULL || caller->mm == NULL)
    return -1;

  mm = caller->mm;
  pte = walk_pgtbl(mm, pgn, 1);
  if (pte == NULL)
    return -1;

  CLRBIT(*pte, PAGING_PTE_PRESENT_MASK);
  SETBIT(*pte, PAGING_PTE_SWAPPED_MASK);

  SETVAL(*pte, (addr_t)swptyp, PAGING_PTE_SWPTYP_MASK, PAGING_PTE_SWPTYP_LOBIT);
  SETVAL(*pte, swpoff, PAGING_PTE_SWPOFF_MASK, PAGING_PTE_SWPOFF_LOBIT);

  return 0;
}

/*
 * pte_set_fpn - Set PTE entry for on-line page
 * @mm    : process memory mapping struct
 * @pgn   : target page number
 * @fpn   : frame page number (FPN)
 * @caller: caller process
 */
int pte_set_fpn(struct mm_struct *mm, addr_t pgn, addr_t fpn, struct pcb_t *caller)
{
  addr_t *pte = NULL;

  if (caller != NULL && caller->mm != NULL)
    mm = caller->mm;
  if (mm == NULL)
    return -1;

  pte = walk_pgtbl(mm, pgn, 1);
  if (pte == NULL)
    return -1;

  SETBIT(*pte, PAGING_PTE_PRESENT_MASK);
  CLRBIT(*pte, PAGING_PTE_SWAPPED_MASK);

  SETVAL(*pte, fpn, PAGING_PTE_FPN_MASK, PAGING_PTE_FPN_LOBIT);

  return 0;
}


/* Get PTE page table entry
 * @mm     : process memory mapping struct
 * @pgn    : page number
 * @caller : caller process
 * @ret    : page table entry (0 if page/branch is not mapped)
 **/
addr_t pte_get_entry(struct mm_struct *mm, addr_t pgn, struct pcb_t *caller)
{
  addr_t *pte = NULL;

  if (caller != NULL && caller->mm != NULL)
    mm = caller->mm;
  if (mm == NULL)
    return 0;

  pte = walk_pgtbl(mm, pgn, 0);
  if (pte == NULL)
    return 0;

  return *pte;
}

/* Set PTE page table entry
 * @mm      : process memory mapping struct
 * @pgn     : page number
 * @pte_val : raw PTE value to store
 * @caller  : caller process
 **/
int pte_set_entry(struct mm_struct *mm, addr_t pgn, uint64_t pte_val, struct pcb_t *caller)
{
  addr_t *pte = NULL;

  if (caller != NULL && caller->mm != NULL)
    mm = caller->mm;
  if (mm == NULL)
    return -1;

  pte = walk_pgtbl(mm, pgn, 1);
  if (pte == NULL)
    return -1;

  *pte = pte_val;
  return 0;
}

/*
 * vmap_pgd_memset - map a range of page at aligned address
 */
int vmap_pgd_memset(struct pcb_t *caller,           // process call
                    addr_t addr,                       // start address which is aligned to pagesz
                    int pgnum)                      // num of mapping page
{
  int pgit = 0;
  uint64_t pattern = 0xdeadbeef;
  addr_t pgn;

  if (caller == NULL || caller->mm == NULL || pgnum < 0)
    return -1;

#ifdef MM64
  pgn = addr >> PAGING64_ADDR_PT_SHIFT;
#else
  pgn = PAGING_PGN(addr);
#endif

  /* memset the page table with given pattern */
  for (pgit = 0; pgit < pgnum; pgit++)
  {
    if (pte_set_entry(caller->mm, pgn + pgit, pattern, caller) != 0)
      return -1;
  }

  return 0;
}

/*
 * vmap_page_range - map a range of page at aligned address
 */
addr_t vmap_page_range(struct pcb_t *caller,           // process call
                    addr_t addr,                       // start address which is aligned to pagesz // start
                    int pgnum,                      // num of mapping page
                    struct framephy_struct *frames, // list of the mapped frames
                    struct vm_rg_struct *ret_rg)    // return mapped region, the real mapped fp
{                                                   // no guarantee all given pages are mapped
  struct framephy_struct *fpit = frames;
  int pgit = 0;
  addr_t pgn;

  if (caller == NULL || caller->mm == NULL || pgnum < 0)
    return -1;

#ifdef MM64
  pgn = addr >> PAGING64_ADDR_PT_SHIFT;
#else
  pgn = PAGING_PGN(addr);
#endif

  /* Map range of frame to address space [addr to addr + pgnum * PAGING64_PAGESZ] */
  for (pgit = 0; pgit < pgnum && fpit != NULL; pgit++)
  {
    if (pte_set_fpn(caller->mm, pgn + pgit, fpit->fpn, caller) != 0)
      return -1;
    /* Tracking for later page replacement activities: enqueue new usage page */
    enlist_pgn_node(&caller->mm->fifo_pgn, pgn + pgit);
    fpit = fpit->fp_next;
  }

  /* Update the rg_end, rg_start and vmaid of ret_rg */
  if (ret_rg != NULL)
  {
    ret_rg->rg_start = addr;
#ifdef MM64
    ret_rg->rg_end = addr + (addr_t)pgit * PAGING64_PAGESZ;
#else
    ret_rg->rg_end = addr + (addr_t)pgit * PAGING_PAGESZ;
#endif
    ret_rg->vmaid = 0;
  }

  return 0;
}

/*
 * alloc_pages_range - allocate req_pgnum of frame in ram
 * @caller    : caller
 * @req_pgnum : request page num
 * @frm_lst   : frame list
 */

addr_t alloc_pages_range(struct pcb_t *caller, int req_pgnum, struct framephy_struct **frm_lst)
{
  addr_t fpn;
  int pgit;
  struct framephy_struct *newfp_str = NULL;
  struct framephy_struct **cur = frm_lst;

  if (caller == NULL || caller->krnl == NULL || caller->krnl->mram == NULL ||
      frm_lst == NULL || req_pgnum < 0)
    return -3000;

  *frm_lst = NULL;

  for (pgit = 0; pgit < req_pgnum; pgit++)
  {
    if (MEMPHY_get_freefp(caller->krnl->mram, &fpn) != 0)
      break;

    newfp_str = malloc(sizeof(struct framephy_struct));
    if (newfp_str == NULL)
    {
      MEMPHY_put_freefp(caller->krnl->mram, fpn);
      break;
    }

    newfp_str->fpn = fpn;
    newfp_str->fp_next = NULL;
    newfp_str->owner = caller->mm;
    *cur = newfp_str;
    cur = &newfp_str->fp_next;
  }

  if (pgit < req_pgnum)
  {
    /* Rollback partially allocated frames when RAM does not have enough frames */
    while (*frm_lst != NULL)
    {
      struct framephy_struct *tmp = *frm_lst;
      *frm_lst = tmp->fp_next;
      MEMPHY_put_freefp(caller->krnl->mram, tmp->fpn);
      free(tmp);
    }
    return -3000;
  }

  return 0;
}

/*
 * vm_map_ram - do the mapping all vm are to ram storage device
 * @caller    : caller
 * @astart    : vm area start
 * @aend      : vm area end
 * @mapstart  : start mapping point
 * @incpgnum  : number of mapped page
 * @ret_rg    : returned region
 */
addr_t vm_map_ram(struct pcb_t *caller, addr_t astart, addr_t aend, addr_t mapstart, int incpgnum, struct vm_rg_struct *ret_rg)
{
  struct framephy_struct *frm_lst = NULL;
  addr_t ret_alloc = 0;

  (void)astart;
  (void)aend;

  /*@bksysnet: author provides a feasible solution of getting frames
   *FATAL logic in here, wrong behaviour if we have not enough page
   *i.e. we request 1000 frames meanwhile our RAM has size of 3 frames
   *Don't try to perform that case in this simple work, it will result
   *in endless procedure of swap-off to get frame and we have not provide
   *duplicate control mechanism, keep it simple
   */
  ret_alloc = alloc_pages_range(caller, incpgnum, &frm_lst);

  if ((int64_t)ret_alloc < 0 && (int64_t)ret_alloc != -3000)
    return -1;

  /* Out of memory */
  if ((int64_t)ret_alloc == -3000)
  {
    return -1;
  }

  /* Map allocated physical frames into the 5-level page table */
  if (vmap_page_range(caller, mapstart, incpgnum, frm_lst, ret_rg) != 0)
  {
    while (frm_lst != NULL)
    {
      struct framephy_struct *tmp = frm_lst;
      frm_lst = tmp->fp_next;
      MEMPHY_put_freefp(caller->krnl->mram, tmp->fpn);
      free(tmp);
    }
    return -1;
  }

  /* Release temporary framephy list nodes after mapping succeeds */
  while (frm_lst != NULL)
  {
    struct framephy_struct *tmp = frm_lst;
    frm_lst = tmp->fp_next;
    free(tmp);
  }

  return 0;
}

/* Swap copy content page from source frame to destination frame
 * @mpsrc  : source memphy
 * @srcfpn : source physical page number (FPN)
 * @mpdst  : destination memphy
 * @dstfpn : destination physical page number (FPN)
 **/
int __swap_cp_page(struct memphy_struct *mpsrc, addr_t srcfpn,
                   struct memphy_struct *mpdst, addr_t dstfpn)
{
  int cellidx;
  addr_t addrsrc, addrdst;

  if (mpsrc == NULL || mpdst == NULL)
    return -1;

  for (cellidx = 0; cellidx < PAGING64_PAGESZ; cellidx++)
  {
    BYTE data = 0;
    addrsrc = srcfpn * PAGING64_PAGESZ + cellidx;
    addrdst = dstfpn * PAGING64_PAGESZ + cellidx;

    if (MEMPHY_read(mpsrc, addrsrc, &data) != 0)
      return -1;
    if (MEMPHY_write(mpdst, addrdst, data) != 0)
      return -1;
  }

  return 0;
}

/*
 * Initialize an empty Memory Management instance
 * @mm:     self mm
 * @caller: mm owner
 */
int init_mm(struct mm_struct *mm, struct pcb_t *caller)
{
  struct vm_area_struct *vma0;
  struct vm_rg_struct *first_rg;

  (void)caller;
  if (mm == NULL)
    return -1;

  vma0 = malloc(sizeof(struct vm_area_struct));
  if (vma0 == NULL)
    return -1;

  /* Allocate root PGD table only; P4D/PUD/PMD/PT tables are allocated on demand */
  mm->pgd = calloc(PAGING64_TBL_ENTRIES, sizeof(addr_t));
  if (mm->pgd == NULL)
  {
    free(vma0);
    return -1;
  }
  mm->p4d = NULL;
  mm->pud = NULL;
  mm->pmd = NULL;
  mm->pt = NULL;

  /* By default the owner comes with at least one vma */
  vma0->vm_id = 0;
  vma0->vm_start = 0;
  vma0->vm_end = vma0->vm_start;
  vma0->sbrk = vma0->vm_start;
  first_rg = init_vm_rg(vma0->vm_start, vma0->vm_end);
  if (first_rg == NULL)
  {
    free(mm->pgd);
    mm->pgd = NULL;
    free(vma0);
    return -1;
  }
  vma0->vm_freerg_list = NULL;
  enlist_vm_rg_node(&vma0->vm_freerg_list, first_rg);

  /* Initialize VMA0 links and owner back-pointer */
  vma0->vm_next = NULL;
  vma0->vm_mm = mm;

  /* Bind VMA list and clear symbol table / FIFO tracking */
  mm->mmap = vma0;
  for (int i = 0; i < PAGING_MAX_SYMTBL_SZ; i++)
  {
    mm->symrgtbl[i].rg_start = 0;
    mm->symrgtbl[i].rg_end = 0;
    mm->symrgtbl[i].rg_next = NULL;
  }
  mm->fifo_pgn = NULL;
  mm->kcpooltbl = NULL;

  return 0;
}

struct vm_rg_struct *init_vm_rg(addr_t rg_start, addr_t rg_end)
{
  struct vm_rg_struct *rgnode = malloc(sizeof(struct vm_rg_struct));
  if (rgnode == NULL)
    return NULL;

  rgnode->rg_start = rg_start;
  rgnode->rg_end = rg_end;
  rgnode->rg_next = NULL;

  return rgnode;
}

int enlist_vm_rg_node(struct vm_rg_struct **rglist, struct vm_rg_struct *rgnode)
{
  if (rglist == NULL || rgnode == NULL)
    return -1;

  rgnode->rg_next = *rglist;
  *rglist = rgnode;

  return 0;
}

int enlist_pgn_node(struct pgn_t **plist, addr_t pgn)
{
  struct pgn_t *pnode;

  if (plist == NULL)
    return -1;

  pnode = malloc(sizeof(struct pgn_t));
  if (pnode == NULL)
    return -1;

  pnode->pgn = pgn;
  pnode->pg_next = *plist;
  *plist = pnode;

  return 0;
}

int print_list_fp(struct framephy_struct *ifp)
{
  struct framephy_struct *fp = ifp;

  printf("print_list_fp: ");
  if (fp == NULL) { printf("NULL list\n"); return -1;}
  printf("\n");
  while (fp != NULL)
  {
    printf("fp[" FORMAT_ADDR "]\n", fp->fpn);
    fp = fp->fp_next;
  }
  printf("\n");
  return 0;
}

int print_list_rg(struct vm_rg_struct *irg)
{
  struct vm_rg_struct *rg = irg;

  printf("print_list_rg: ");
  if (rg == NULL) { printf("NULL list\n"); return -1; }
  printf("\n");
  while (rg != NULL)
  {
    printf("rg[" FORMAT_ADDR "->"  FORMAT_ADDR "]\n", rg->rg_start, rg->rg_end);
    rg = rg->rg_next;
  }
  printf("\n");
  return 0;
}

int print_list_vma(struct vm_area_struct *ivma)
{
  struct vm_area_struct *vma = ivma;

  printf("print_list_vma: ");
  if (vma == NULL) { printf("NULL list\n"); return -1; }
  printf("\n");
  while (vma != NULL)
  {
    printf("va[" FORMAT_ADDR "->" FORMAT_ADDR "]\n", vma->vm_start, vma->vm_end);
    vma = vma->vm_next;
  }
  printf("\n");
  return 0;
}

int print_list_pgn(struct pgn_t *ip)
{
  printf("print_list_pgn: ");
  if (ip == NULL) { printf("NULL list\n"); return -1; }
  printf("\n");
  while (ip != NULL)
  {
    printf("va[" FORMAT_ADDR "]-\n", ip->pgn);
    ip = ip->pg_next;
  }
  printf("\n");
  return 0;
}

int print_pgtbl(struct pcb_t *caller, addr_t start, addr_t end)
{
  struct mm_struct *mm;
  addr_t pgd = 0, p4d = 0, pud = 0, pmd = 0, pt = 0;
  addr_t *p4d_tbl, *pud_tbl, *pmd_tbl;

  (void)end;

  if (caller == NULL || caller->mm == NULL)
    return -1;

  mm = caller->mm;
  if (mm->pgd == NULL)
    return -1;

  get_pd_from_address(start, &pgd, &p4d, &pud, &pmd, &pt);

  p4d_tbl = (addr_t *)(uintptr_t)mm->pgd[pgd];
  if (p4d_tbl == NULL)
    return -1;
  pud_tbl = (addr_t *)(uintptr_t)p4d_tbl[p4d];
  if (pud_tbl == NULL)
    return -1;
  pmd_tbl = (addr_t *)(uintptr_t)pud_tbl[pud];
  if (pmd_tbl == NULL)
    return -1;

  /* Dump the directory addresses matching reference output format */
  printf(" PDG=%llx P4g=%llx PUD=%llx PMD=%llx\n",
         (unsigned long long)(uintptr_t)(mm->pgd + pgd),
         (unsigned long long)(uintptr_t)(p4d_tbl + p4d),
         (unsigned long long)(uintptr_t)(pud_tbl + pud),
         (unsigned long long)(uintptr_t)(pmd_tbl + pmd));

  return 0;
}

#endif  //def MM64
